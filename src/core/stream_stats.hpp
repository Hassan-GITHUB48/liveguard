#pragma once

#include <chrono>
#include <cstddef>
#include <optional>
#include <vector>

namespace liveguard {

using Clock = std::chrono::steady_clock;

struct StreamReport {
    std::size_t frames = 0;
    double fps = 0.0;
    Clock::duration decode_p50{};
    Clock::duration decode_p95{};
    Clock::duration decode_max{};
};

// Collects per-frame timings and produces one report per interval.
// Takes time points as arguments instead of reading the clock, so tests are deterministic.
class StreamStats {
  public:
    explicit StreamStats(Clock::duration interval) : interval_(interval) {}

    // Returns a report when this frame completes an interval.
    std::optional<StreamReport> add(Clock::time_point received_at, Clock::time_point decoded_at);

    // Call after a disconnect, so the gap does not count as slow frames.
    void reset();

  private:
    Clock::duration interval_;
    std::optional<Clock::time_point> window_start_;
    std::vector<Clock::duration> decode_times_;
};

}  // namespace liveguard
