#pragma once

#include <cstdint>
#include <functional>
#include <stop_token>

#include "core/frame.hpp"
#include "core/options.hpp"

namespace liveguard {

struct PipelineTotals {
    std::uint64_t queued = 0;
    std::uint64_t processed = 0;
    std::uint64_t dropped = 0;
};

// Ingest on the calling thread -> bounded queue -> options.workers threads running `process`,
// which must therefore be safe to call concurrently. Returns when stop is requested, after the
// workers have finished the frames already queued and exited.
PipelineTotals run_pipeline(const std::stop_token& stop, const Options& options,
                            const std::function<void(const Frame&)>& process);

}  // namespace liveguard
