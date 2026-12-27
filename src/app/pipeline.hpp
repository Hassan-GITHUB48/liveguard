#pragma once

#include <cstdint>
#include <functional>
#include <stop_token>

#include "core/frame.hpp"
#include "core/options.hpp"
#include "core/pipeline_stats.hpp"

struct AVFrame;

namespace liveguard {

// Counts frame pairs.
struct PipelineTotals {
    std::uint64_t queued = 0;
    std::uint64_t processed = 0;
    std::uint64_t dropped = 0;
};

using PairHandler = std::function<void(const FramePair&)>;
using StatsSink = std::function<void(const PipelineStats&)>;
using PictureSink = std::function<void(const AVFrame&)>;

// Ingest on the calling thread -> bounded queue -> options.workers threads. `make_handler` is
// called once per worker, so each can have its own state without locking. Returns when stop is
// requested, after the workers have finished the pairs already queued and exited.
//
// `on_stats` is called on the ingest thread once per options.stats_interval while frames arrive,
// so silence means that the camera is offline. `on_picture` is called there with every decoded
// picture, after the workers have been given that frame. Both must be quick, since they delay the
// next frame.
PipelineTotals run_pipeline(
    const std::stop_token& stop, const Options& options,
    const std::function<PairHandler()>& make_handler,
    const StatsSink& on_stats = [](const PipelineStats&) {},
    const PictureSink& on_picture = [](const AVFrame&) {});

}  // namespace liveguard
