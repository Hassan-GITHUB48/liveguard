#include <arpa/inet.h>
#include <gtest/gtest.h>
#include <sys/socket.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <thread>

#include "ingest/ingest_loop.hpp"

namespace {

using namespace std::chrono_literals;
using liveguard::Clock;
using liveguard::IngestConfig;
using liveguard::StreamError;
using liveguard::VideoStream;

// A clip in Y4M, an uncompressed format simple enough to write by hand. The luma of frame i
// is i, so a test can tell the frames apart. No media file has to be committed.
class TestClip {
  public:
    explicit TestClip(int frames)
        : path_(std::filesystem::temp_directory_path() /
                ("liveguard_" + std::to_string(getpid()) + ".y4m")) {
        std::ofstream out(path_, std::ios::binary);
        out << "YUV4MPEG2 W64 H48 F25:1 C420\n";
        for (int i = 0; i < frames; ++i) {
            out << "FRAME\n" << std::string(64UL * 48, static_cast<char>(i));  // Y
            out << std::string(2UL * 32 * 24, '\x80');                         // U and V
        }
    }
    TestClip(const TestClip&) = delete;
    TestClip& operator=(const TestClip&) = delete;
    TestClip(TestClip&&) = delete;
    TestClip& operator=(TestClip&&) = delete;
    ~TestClip() {
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
    }

    [[nodiscard]] std::string url() const { return path_.string(); }

  private:
    std::filesystem::path path_;
};

// Accepts TCP connections but never answers, like a camera that has hung.
class SilentServer {
  public:
    SilentServer() : socket_(socket(AF_INET, SOCK_STREAM, 0)) {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t size = sizeof(address);
        auto* generic = reinterpret_cast<sockaddr*>(&address);
        if (bind(socket_, generic, size) != 0 || listen(socket_, 8) != 0 ||
            getsockname(socket_, generic, &size) != 0) {
            throw std::runtime_error("cannot start test server");
        }
        port_ = ntohs(address.sin_port);
    }
    SilentServer(const SilentServer&) = delete;
    SilentServer& operator=(const SilentServer&) = delete;
    SilentServer(SilentServer&&) = delete;
    SilentServer& operator=(SilentServer&&) = delete;
    ~SilentServer() { close(socket_); }

    [[nodiscard]] std::string url() const {
        return "rtsp://127.0.0.1:" + std::to_string(port_) + "/cam";
    }

  private:
    int socket_;
    int port_ = 0;
};

TEST(VideoStream, DecodesEveryFrameInOrderThenReportsTheDrop) {
    const TestClip clip(5);
    VideoStream stream(clip.url(), std::stop_token{}, 1s);
    EXPECT_EQ(stream.description(), "rawvideo 64x48");

    for (int i = 0; i < 5; ++i) {
        const auto before = Clock::now();
        const auto frame = stream.next();
        ASSERT_TRUE(frame);
        EXPECT_EQ(frame->picture->data[0][0], i);
        EXPECT_GE(frame->received_at, before);
        EXPECT_GE(frame->decoded_at, frame->received_at);
    }
    EXPECT_THROW(stream.next(), StreamError);
}

TEST(VideoStream, ReturnsNothingOnceStopped) {
    const TestClip clip(5);
    std::stop_source stop;
    VideoStream stream(clip.url(), stop.get_token(), 1s);
    ASSERT_TRUE(stream.next());
    stop.request_stop();
    EXPECT_FALSE(stream.next());
}

TEST(VideoStream, TimesOutOnASilentServer) {
    const SilentServer server;
    const auto start = Clock::now();
    EXPECT_THROW(VideoStream(server.url(), std::stop_token{}, 200ms), StreamError);
    EXPECT_GE(Clock::now() - start, 200ms);
    EXPECT_LT(Clock::now() - start, 5s);
}

TEST(IngestLoop, ReconnectsAfterTheStreamDrops) {
    const TestClip clip(5);
    const IngestConfig config{.url = clip.url(), .backoff_initial = 1ms, .backoff_max = 1ms};
    std::stop_source stop;
    int frames = 0;
    // The clip has 5 frames, so reaching 12 takes three connections.
    liveguard::run_ingest(stop.get_token(), config, [&](const liveguard::DecodedFrame&) {
        if (++frames == 12) {
            stop.request_stop();
        }
    });
    EXPECT_EQ(frames, 12);
}

TEST(IngestLoop, StopInterruptsABlockedConnection) {
    const SilentServer server;
    const IngestConfig config{.url = server.url(), .timeout = 20s};
    std::jthread ingest([&](const std::stop_token& stop) {
        liveguard::run_ingest(stop, config, [](const liveguard::DecodedFrame&) {});
    });
    std::this_thread::sleep_for(100ms);  // Let it block inside FFmpeg.
    const auto start = Clock::now();
    ingest.request_stop();
    ingest.join();
    EXPECT_LT(Clock::now() - start, 5s);
}

TEST(IngestLoop, StopInterruptsTheReconnectWait) {
    const IngestConfig config{
        .url = "/nonexistent/clip.y4m", .backoff_initial = 20s, .backoff_max = 20s};
    std::jthread ingest([&](const std::stop_token& stop) {
        liveguard::run_ingest(stop, config, [](const liveguard::DecodedFrame&) {});
    });
    std::this_thread::sleep_for(100ms);
    const auto start = Clock::now();
    ingest.request_stop();
    ingest.join();
    EXPECT_LT(Clock::now() - start, 5s);
}

}  // namespace
