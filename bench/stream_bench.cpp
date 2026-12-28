#include <sys/resource.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "app/detection.hpp"
#include "bench.hpp"
#include "ingest/ffmpeg_ptr.hpp"
#include "ingest/snapshot_thread.hpp"
#include "server/web_server.hpp"
#include "web_client.hpp"

namespace liveguard::bench {
namespace {

using namespace std::chrono_literals;

// The benchmark clip flashes a box here on every second frame, so every frame has motion. With no
// merge window, each one is a new event, which gives one latency sample per frame.
DetectionConfig flashing_box_config() {
    DetectionConfig config;
    config.merge_window = 0ms;
    config.zones = {{.name = "box", .polygon = {{0, 0}, {0.1, 0}, {0.1, 0.2}, {0, 0.2}}}};
    return config;
}

struct Alert {
    std::uint64_t id;
    Clock::time_point received_at;  // When the frame's packet had fully arrived.
    Clock::time_point published_at;
};

// Stands in for an open dashboard page: connects, and notes when each message arrives.
class Page {
  public:
    explicit Page(std::uint16_t port) : client_(port), thread_([this] { read(); }) {}

    // Call after the server has closed the connection.
    std::vector<Clock::duration> delays(const std::vector<Alert>& alerts, Clock::time_point begin,
                                        Clock::time_point end) {
        thread_.join();
        std::vector<Clock::duration> result;
        for (const auto& [arrived_at, text] : messages_) {
            const auto message = nlohmann::json::parse(text);
            if (message.at("type") != "event" || message.at("state") != "started") {
                continue;
            }
            const auto alert =
                std::ranges::find(alerts, message.at("id").get<std::uint64_t>(), &Alert::id);
            if (alert != alerts.end() && alert->received_at >= begin && alert->received_at < end) {
                result.push_back(arrived_at - alert->received_at);
            }
        }
        return result;
    }

  private:
    void read() {
        constexpr int kText = 1;
        constexpr int kClose = 8;
        client_.upgrade();
        for (auto message = client_.next_message(); message.opcode != kClose;
             message = client_.next_message()) {
            if (message.opcode == kText) {
                messages_.emplace_back(Clock::now(), std::move(message.payload));
            }
        }
    }

    testing::WebClient client_;
    std::vector<std::pair<Clock::time_point, std::string>> messages_;
    std::jthread thread_;
};

// How far decoding is behind the camera. The camera's timestamps have an unknown offset from our
// clock, so this is relative to the most punctual frame seen. Used on the ingest thread only.
class CameraClock {
  public:
    void add(const AVFrame& picture) {
        if (picture.pts == AV_NOPTS_VALUE) {
            ++untimed_;                  // Can happen at the start of a stream.
            lost_ -= previous_ ? 1 : 0;  // It arrived, though the next gap will include it.
            return;
        }
        const std::chrono::duration<std::int64_t, std::ratio<1, 90'000>> camera_time(picture.pts);
        if (previous_ && camera_time <= *previous_) {
            throw std::runtime_error("the stream restarted, so this run is not valid");
        }
        if (previous_) {
            // Frames missing from the timestamps never reached us.
            constexpr int kFps = 25;
            lost_ += (camera_time - *previous_) * kFps / 1s - 1;
        }
        previous_ = camera_time;
        const auto offset = Clock::now().time_since_epoch() -
                            std::chrono::duration_cast<Clock::duration>(camera_time);
        smallest_offset_ = std::min(smallest_offset_, offset);
        behind_ = offset - smallest_offset_;
    }
    [[nodiscard]] Clock::duration behind() const { return behind_; }
    [[nodiscard]] std::int64_t lost() const { return lost_; }
    [[nodiscard]] int untimed() const { return untimed_; }

  private:
    std::optional<std::chrono::duration<std::int64_t, std::ratio<1, 90'000>>> previous_;
    Clock::duration smallest_offset_ = Clock::duration::max();
    Clock::duration behind_{};
    std::int64_t lost_ = 0;
    int untimed_ = 0;
};

// CPU time used by all threads of this process so far.
std::chrono::duration<double> cpu_time() {
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
    const auto seconds = [](const timeval& t) {
        return std::chrono::seconds(t.tv_sec) + std::chrono::microseconds(t.tv_usec);
    };
    return seconds(usage.ru_utime) + seconds(usage.ru_stime);
}

}  // namespace

// The same wiring as src/main.cpp, timed from "packet received" to "alert published".
nlohmann::json run_stream(const Args& args) {
    const Options options{
        .url = args.text("url"),
        .workers = static_cast<std::size_t>(args.number("workers")),
        .overflow =
            args.text("overflow") == "block" ? OverflowPolicy::kBlock : OverflowPolicy::kDropOldest,
        .simulated_work = std::chrono::milliseconds(args.number("simulate-work-ms"))};
    const auto config = flashing_box_config();

    std::vector<Alert> alerts;  // Written under the tracker's lock.
    CameraClock camera;
    std::vector<Clock::duration> decode_medians;  // One per stats report, so one every 2 s.
    PipelineTotals totals;
    std::optional<WebServer> server(std::in_place, 0, config.zones);
    std::optional<SnapshotThread> snapshots(
        std::in_place, 1s, [&](Snapshot snapshot) { server->publish(std::move(snapshot)); });
    std::optional<Page> page;
    if (args.number("page") != 0) {
        page.emplace(server->port());
    }

    std::jthread pipeline([&](const std::stop_token& stop) {
        totals = run_detection(
            stop, options, config,
            [&](const MotionEvent& event) {
                server->publish(event);
                if (event.state == MotionEvent::State::kStarted) {
                    alerts.push_back({.id = event.id,
                                      .received_at = event.first_motion,
                                      .published_at = Clock::now()});
                }
            },
            [&](const PipelineStats& stats) {
                decode_medians.push_back(stats.stream.decode_p50);
                server->publish(stats);
            },
            [&](const AVFrame& picture) {
                camera.add(picture);
                if (server->has_viewers()) {
                    snapshots->offer(picture);
                }
            });
    });

    std::this_thread::sleep_for(4s);  // Connect, and let the first keyframe burst pass.
    const auto begin = Clock::now();
    const auto cpu_begin = cpu_time();
    std::this_thread::sleep_for(std::chrono::seconds(args.number("seconds")));
    const auto end = Clock::now();
    const auto cpu_used = cpu_time() - cpu_begin;
    pipeline.request_stop();
    pipeline.join();
    snapshots.reset();
    server.reset();

    std::vector<Clock::duration> published;
    for (const Alert& alert : alerts) {
        if (alert.received_at >= begin && alert.received_at < end) {
            published.push_back(alert.published_at - alert.received_at);
        }
    }
    return {{"alert_published", summarise(published)},
            {"alert_at_page", page ? summarise(page->delays(alerts, begin, end)) : nullptr},
            {"decode_p50_us", summarise(decode_medians)["p50_us"]},
            {"cpu_percent_of_one_core", 100 * cpu_used.count() / to_seconds(end - begin)},
            {"queued", totals.queued},
            {"dropped", totals.dropped},
            {"lost_before_decoder", camera.lost()},
            {"frames_without_timestamp", camera.untimed()},
            {"behind_camera_ms", to_us(camera.behind()) / 1000}};
}

}  // namespace liveguard::bench
