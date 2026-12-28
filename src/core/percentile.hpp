#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

#include "core/stream_stats.hpp"

namespace liveguard {

// Nearest-rank percentile: the smallest sample with at least `percent`% of samples at or below it.
// Throws std::out_of_range if there are no samples.
inline Clock::duration percentile(const std::vector<Clock::duration>& sorted, std::size_t percent) {
    const std::size_t rank = (sorted.size() * percent + 99) / 100;
    return sorted.at(std::max<std::size_t>(rank, 1) - 1);
}

}  // namespace liveguard
