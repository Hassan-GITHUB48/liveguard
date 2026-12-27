#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string>

#include "core/stream_stats.hpp"
#include "ingest/ffmpeg_ptr.hpp"

namespace liveguard {

// The stream could not be opened, or it dropped. The caller should reconnect.
class StreamError : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};

struct DecodedFrame {
    const AVFrame* picture;         // Owned by the VideoStream; valid until its next call.
    Clock::time_point received_at;  // The compressed packet had fully arrived.
    Clock::time_point decoded_at;
    bool starts_stream;  // First frame of this connection: unrelated to any earlier frame.
};

// One connection to a video source. Reconnecting means creating a new VideoStream.
class VideoStream {
  public:
    // Throws StreamError if the source cannot be opened. No single network wait lasts longer
    // than `timeout`, and a stop request ends any wait early.
    VideoStream(const std::string& url, std::stop_token stop, std::chrono::milliseconds timeout);

    // FFmpeg holds a pointer to interrupt_, so the object must stay where it is.
    VideoStream(const VideoStream&) = delete;
    VideoStream& operator=(const VideoStream&) = delete;
    VideoStream(VideoStream&&) = delete;
    VideoStream& operator=(VideoStream&&) = delete;
    ~VideoStream() = default;

    // Blocks for the next frame. Returns nullopt once stop is requested; throws StreamError if
    // the stream ends or drops.
    std::optional<DecodedFrame> next();

    // For example "h264 768x432".
    [[nodiscard]] std::string description() const;

  private:
    // FFmpeg polls this during blocking I/O and gives up when it returns non-zero.
    struct Interrupt {
        std::stop_token stop;
        std::chrono::milliseconds timeout;
        Clock::time_point deadline;

        void restart() { deadline = Clock::now() + timeout; }
        static int should_abort(void* self);
    };

    void open_input(const std::string& url);
    void open_decoder();
    bool send_next_packet();  // False if stop was requested.

    // Declared first so it is destroyed last: closing the input still polls it.
    Interrupt interrupt_;
    FormatPtr format_;
    CodecPtr codec_;
    PacketPtr packet_;
    FramePtr frame_;
    int video_index_ = -1;

    // Arrival times of recent packets. The decoder carries a pointer to the matching slot from
    // packet to frame. 64 slots outlast H.264's maximum reordering of 16 frames.
    std::array<Clock::time_point, 64> arrival_times_{};
    std::size_t next_slot_ = 0;
    bool first_frame_ = true;
};

}  // namespace liveguard
