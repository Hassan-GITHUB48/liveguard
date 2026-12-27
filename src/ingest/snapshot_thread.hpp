#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <stop_token>
#include <thread>

#include "core/snapshot.hpp"
#include "core/stream_stats.hpp"
#include "ingest/ffmpeg_ptr.hpp"

namespace liveguard {

// Turns some of the decoded pictures into JPEGs on its own low-priority thread.
//
// The hand-over is a single slot, not a queue: a newer picture replaces one that is still
// waiting. So however slow encoding is, offer() never waits for it and pictures never pile up.
class SnapshotThread {
  public:
    using Sink = std::function<void(Snapshot)>;

    // Calls `sink` on the snapshot thread, at most once per `interval`.
    SnapshotThread(std::chrono::milliseconds interval, Sink sink);

    // Call from one thread only. Takes a reference to the picture, without copying its pixels.
    void offer(const AVFrame& picture);

  private:
    void run(const std::stop_token& stop);

    const std::chrono::milliseconds interval_;
    const Sink sink_;
    Clock::time_point next_due_;  // Used only by offer().

    std::mutex mutex_;  // Guards waiting_. Held only to swap a pointer, never while encoding.
    std::condition_variable_any arrived_;
    FramePtr waiting_;

    std::jthread thread_;  // Last, so it is joined before the members it uses are destroyed.
};

}  // namespace liveguard
