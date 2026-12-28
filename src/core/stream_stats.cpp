#include "core/stream_stats.hpp"

#include <algorithm>

#include "core/percentile.hpp"

namespace liveguard {

std::optional<StreamReport> StreamStats::add(Clock::time_point received_at,
                                             Clock::time_point decoded_at) {
    // The first frame only starts the clock. N later frames then span exactly N frame gaps.
    if (!window_start_) {
        window_start_ = decoded_at;
        return std::nullopt;
    }

    decode_times_.push_back(decoded_at - received_at);
    const auto elapsed = decoded_at - *window_start_;
    if (elapsed < interval_) {
        return std::nullopt;
    }

    std::ranges::sort(decode_times_);
    const StreamReport report{
        .frames = decode_times_.size(),
        .fps = static_cast<double>(decode_times_.size()) /
               std::chrono::duration<double>(elapsed).count(),
        .decode_p50 = percentile(decode_times_, 50),
        .decode_p95 = percentile(decode_times_, 95),
        .decode_max = decode_times_.back(),
    };
    decode_times_.clear();
    window_start_ = decoded_at;
    return report;
}

void StreamStats::reset() {
    window_start_.reset();
    decode_times_.clear();
}

}  // namespace liveguard
