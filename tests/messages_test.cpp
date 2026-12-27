#include "server/messages.hpp"

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

namespace {

using namespace std::chrono_literals;
using liveguard::Clock;
using liveguard::ClockPair;
using liveguard::MotionEvent;
using nlohmann::json;

TEST(Messages, EventTimesAreWallClockUtc) {
    const ClockPair now{.steady = Clock::time_point{} + 1h,
                        .wall = std::chrono::sys_days{std::chrono::January / 2 / 2027} + 5s};
    MotionEvent event{.id = 3,
                      .state = MotionEvent::State::kStarted,
                      .zone = "gate \"A\" <b>",
                      .first_motion = now.steady - 10s,  // Before midnight.
                      .last_motion = now.steady - 1500ms,
                      .region = {.x = 8, .y = 16, .width = 24, .height = 32},
                      .current_region = {.x = 8, .y = 16, .width = 8, .height = 8},
                      .peak_magnitude = 0.125};
    EXPECT_EQ(json::parse(liveguard::to_json(event, now)), json::parse(R"({
        "type": "event", "id": 3, "state": "started", "zone": "gate \"A\" <b>",
        "first_motion": "2027-01-01T23:59:55.000Z", "last_motion": "2027-01-02T00:00:03.500Z",
        "region": {"x": 8, "y": 16, "width": 24, "height": 32},
        "current_region": {"x": 8, "y": 16, "width": 8, "height": 8}, "peak_magnitude": 0.125
    })"));

    event.state = MotionEvent::State::kOngoing;
    EXPECT_EQ(json::parse(liveguard::to_json(event, now)).at("state"), "ongoing");
    event.state = MotionEvent::State::kEnded;
    EXPECT_EQ(json::parse(liveguard::to_json(event, now)).at("state"), "ended");
}

TEST(Messages, StatsHaveTimesInMilliseconds) {
    const liveguard::PipelineStats stats{.stream = {.frames = 24,
                                                    .fps = 12.0,
                                                    .decode_p50 = 500us,
                                                    .decode_p95 = 1ms,
                                                    .decode_max = 1500us},
                                         .queue_depth = 3,
                                         .queue_capacity = 8,
                                         .processed = 240,
                                         .dropped = 5};
    EXPECT_EQ(json::parse(liveguard::to_json(stats)), json::parse(R"({
        "type": "stats", "fps": 12.0, "decode_ms": {"p50": 0.5, "p95": 1.0, "max": 1.5},
        "queue": {"depth": 3, "capacity": 8}, "processed": 240, "dropped": 5
    })"));
}

}  // namespace
