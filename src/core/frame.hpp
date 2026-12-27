#pragma once

#include <cstdint>
#include <vector>

#include "core/stream_stats.hpp"

namespace liveguard {

// A decoded picture that owns its pixels, so it can move between threads.
struct Frame {
    std::uint64_t sequence = 0;
    Clock::time_point received_at;
    Clock::time_point decoded_at;
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> luma;  // Brightness, width * height bytes, no row padding.
};

}  // namespace liveguard
