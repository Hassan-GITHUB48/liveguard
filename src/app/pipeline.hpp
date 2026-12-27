#pragma once

#include <cstdint>
#include <functional>
#include <stop_token>

#include "core/frame.hpp"
#include "core/options.hpp"

namespace liveguard {

// Counts frame pairs.
struct PipelineTotals {
    std::uint64_t queued = 0;
    std::uint64_t processed = 0;
    std::uint64_t dropped = 0;
};

using PairHandler = std::function<void(const FramePair&)>;

// Ingest on the calling thread -> bounded queue -> options.workers threads. `make_handler` is
// called once per worker, so each can have its own state without locking. Returns when stop is
// requested, after the workers have finished the pairs already queued and exited.
PipelineTotals run_pipeline(const std::stop_token& stop, const Options& options,
                            const std::function<PairHandler()>& make_handler);

}  // namespace liveguard
