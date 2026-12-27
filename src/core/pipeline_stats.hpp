#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "core/stream_stats.hpp"

namespace liveguard {

// How the pipeline is keeping up. `processed` and `dropped` count frame pairs since the start.
struct PipelineStats {
    StreamReport stream{};  // Since the previous report.
    std::size_t queue_depth = 0;
    std::size_t queue_capacity = 0;
    std::uint64_t processed = 0;
    std::uint64_t dropped = 0;
};

// One line for the log.
std::string describe(const PipelineStats& stats);

}  // namespace liveguard
