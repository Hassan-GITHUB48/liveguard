#pragma once

#include <chrono>
#include <string>
#include <vector>

#include "core/pipeline_stats.hpp"
#include "core/snapshot.hpp"
#include "detect/detection_config.hpp"
#include "detect/event_tracker.hpp"

namespace liveguard {

// The same instant on both clocks. Events are timed with the steady clock, which never jumps but
// has no date. This pair is what turns such a time into a date.
struct ClockPair {
    Clock::time_point steady;
    std::chrono::system_clock::time_point wall;

    static ClockPair now() {
        return {.steady = Clock::now(), .wall = std::chrono::system_clock::now()};
    }
};

// JSON messages for the dashboard. "type" is "event", "stats", "zones" or "snapshot". Times are
// ISO 8601 in UTC, which the page shows in local time.
std::string to_json(const MotionEvent& event, const ClockPair& now);
std::string to_json(const PipelineStats& stats);
std::string to_json(const std::vector<Zone>& zones);
std::string to_json(const Snapshot& snapshot);  // Its size only. The JPEG follows as binary.

}  // namespace liveguard
