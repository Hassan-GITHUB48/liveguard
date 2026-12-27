#pragma once

#include <chrono>
#include <string>

#include "core/pipeline_stats.hpp"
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

// JSON messages for the dashboard. "type" is "event" or "stats". Times are ISO 8601 in UTC.
std::string to_json(const MotionEvent& event, const ClockPair& now);
std::string to_json(const PipelineStats& stats);

}  // namespace liveguard
