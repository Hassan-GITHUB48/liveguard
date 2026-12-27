#pragma once

#include <stop_token>

#include "app/pipeline.hpp"
#include "core/options.hpp"
#include "detect/detection_config.hpp"
#include "detect/event_tracker.hpp"

namespace liveguard {

// Runs the pipeline with motion detection on every worker, reporting events to `on_event`.
// `on_stats` and `on_picture` are as in run_pipeline. Returns when stop is requested, after ending
// all open events.
PipelineTotals run_detection(
    const std::stop_token& stop, const Options& options, const DetectionConfig& config,
    EventTracker::Sink on_event, const StatsSink& on_stats = [](const PipelineStats&) {},
    const PictureSink& on_picture = [](const AVFrame&) {});

}  // namespace liveguard
