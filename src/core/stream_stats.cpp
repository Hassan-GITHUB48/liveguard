#include "core/stream_stats.hpp"

#include <algorithm>

namespace liveguard {
namespace {

// Nearest-rank percentile: the smallest sample with at least `percent`% of samples at or below it.
Clock::duration percentile(const std::vector<Clock::duration>& sorted, std::size_t percent) {
    const std::size_t rank = (sorted.size() * percent + 99) / 100;
    return sorted.at(std::max<std::size_t>(rank, 1) - 1);
}

}  // namespace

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
