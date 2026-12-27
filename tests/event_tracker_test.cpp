#include "detect/event_tracker.hpp"

#include <gtest/gtest.h>

#include <thread>
#include <vector>

namespace {

using namespace std::chrono_literals;
using liveguard::Clock;
using liveguard::DetectionConfig;
using liveguard::EventTracker;
using liveguard::Motion;
using liveguard::MotionEvent;
using liveguard::Region;
using State = liveguard::MotionEvent::State;

class EventTrackerTest : public testing::Test {
  protected:
    static DetectionConfig config() {
        DetectionConfig result;
        result.merge_window = 1s;
        result.zones = {{.name = "a", .polygon = {}}, {.name = "b", .polygon = {}}};
        return result;
    }
    static Clock::time_point at(Clock::duration time) { return Clock::time_point{} + 1h + time; }
    static Motion motion(std::size_t zone, int x = 0, double magnitude = 0.1) {
        return {.zone = zone,
                .region = {.x = x, .y = 0, .width = 8, .height = 8},
                .magnitude = magnitude};
    }

    std::vector<MotionEvent> events_;   // Starts and ends.
    std::vector<MotionEvent> updates_;  // Reports in between.
    EventTracker tracker_{config(), [this](const MotionEvent& e) {
                              (e.state == State::kOngoing ? updates_ : events_).push_back(e);
                          }};
};

TEST_F(EventTrackerTest, ReportsTheStartAtOnceAndTheEndAfterTheWindow) {
    tracker_.update(at(0ms), {motion(0)});
    ASSERT_EQ(events_.size(), 1U) << "merging must not delay the alert";
    EXPECT_EQ(events_[0].state, State::kStarted);
    EXPECT_EQ(events_[0].zone, "a");

    tracker_.update(at(1000ms), {});
    EXPECT_EQ(events_.size(), 1U) << "the window has not passed yet";
    tracker_.update(at(1001ms), {});
    ASSERT_EQ(events_.size(), 2U);
    EXPECT_EQ(events_[1].state, State::kEnded);
    EXPECT_EQ(events_[1].id, events_[0].id);
    EXPECT_EQ(events_[1].last_motion, at(0ms));
}

TEST_F(EventTrackerTest, MergesMotionWithinTheWindow) {
    tracker_.update(at(0ms), {motion(0, 0, 0.1)});
    tracker_.update(at(900ms), {motion(0, 80, 0.4)});
    tracker_.update(at(1800ms), {motion(0, 40, 0.2)});
    tracker_.update(at(3s), {});

    ASSERT_EQ(events_.size(), 2U);
    const MotionEvent& ended = events_[1];
    EXPECT_EQ(ended.first_motion, at(0ms));
    EXPECT_EQ(ended.last_motion, at(1800ms));
    EXPECT_EQ(ended.region, (Region{.x = 0, .y = 0, .width = 88, .height = 8}));
    EXPECT_EQ(ended.peak_magnitude, 0.4);
}

TEST_F(EventTrackerTest, ReportsWhereMotionIsNowButNotForEveryFrame) {
    for (int i = 0; i <= 5; ++i) {  // An object moving right, 100 ms per frame.
        tracker_.update(at(i * 100ms), {motion(0, i * 10)});
    }
    ASSERT_EQ(events_.size(), 1U);
    EXPECT_EQ(events_[0].current_region, (Region{.x = 0, .y = 0, .width = 8, .height = 8}));
    ASSERT_EQ(updates_.size(), 1U) << "at most one per 250 ms";
    EXPECT_EQ(updates_[0].id, events_[0].id);
    EXPECT_EQ(updates_[0].last_motion, at(300ms));
    EXPECT_EQ(updates_[0].current_region, (Region{.x = 10, .y = 0, .width = 28, .height = 8}));
    EXPECT_EQ(updates_[0].region, (Region{.x = 0, .y = 0, .width = 38, .height = 8}));

    tracker_.update(at(600ms), {motion(0, 60)});
    ASSERT_EQ(updates_.size(), 2U);
    EXPECT_EQ(updates_[1].current_region, (Region{.x = 40, .y = 0, .width = 28, .height = 8}));
}

TEST_F(EventTrackerTest, MotionAfterTheWindowIsANewEvent) {
    tracker_.update(at(0ms), {motion(0)});
    tracker_.update(at(1500ms), {motion(0)});
    ASSERT_EQ(events_.size(), 3U);
    EXPECT_EQ(events_[1].state, State::kEnded);
    EXPECT_EQ(events_[2].state, State::kStarted);
    EXPECT_NE(events_[2].id, events_[0].id);
}

TEST_F(EventTrackerTest, ZonesAreIndependent) {
    tracker_.update(at(0ms), {motion(0)});
    tracker_.update(at(600ms), {motion(1)});
    tracker_.update(at(1200ms), {});
    ASSERT_EQ(events_.size(), 3U);
    EXPECT_EQ(events_[1].zone, "b");
    EXPECT_EQ(events_[2].zone, "a");
    EXPECT_EQ(events_[2].state, State::kEnded);
}

TEST_F(EventTrackerTest, AcceptsFramesOutOfOrder) {
    tracker_.update(at(200ms), {motion(0)});
    tracker_.update(at(100ms), {motion(0)});
    tracker_.update(at(150ms), {});
    tracker_.flush();
    ASSERT_EQ(events_.size(), 2U);
    EXPECT_EQ(events_[1].first_motion, at(100ms));
    EXPECT_EQ(events_[1].last_motion, at(200ms));
}

TEST_F(EventTrackerTest, FlushEndsOpenEventsOnce) {
    tracker_.update(at(0ms), {motion(0), motion(1)});
    tracker_.flush();
    tracker_.flush();
    EXPECT_EQ(events_.size(), 4U);
}

TEST_F(EventTrackerTest, IsSafeAcrossWorkers) {
    {
        std::vector<std::jthread> workers;
        workers.reserve(4);
        for (int w = 0; w < 4; ++w) {
            workers.emplace_back([this, w] {
                for (int i = 0; i < 1000; ++i) {
                    tracker_.update(at(i * 10ms), {motion(static_cast<std::size_t>(w % 2))});
                }
            });
        }
    }
    tracker_.flush();
    // Every start has exactly one matching end, reported after it.
    std::vector<std::uint64_t> open;
    for (const MotionEvent& event : events_) {
        if (event.state == State::kStarted) {
            open.push_back(event.id);
        } else {
            EXPECT_EQ(std::erase(open, event.id), 1U);
        }
    }
    EXPECT_TRUE(open.empty());
}

TEST(DescribeEvent, IsReadable) {
    MotionEvent event{.id = 3,
                      .state = State::kStarted,
                      .zone = "gate",
                      .first_motion = Clock::time_point{},
                      .last_motion = Clock::time_point{} + 1500ms,
                      .region = {.x = 8, .y = 16, .width = 24, .height = 32},
                      .peak_magnitude = 0.125};
    EXPECT_EQ(liveguard::describe(event),
              "motion #3 started in gate: region=8,16 24x32 peak=12.5%");
    event.state = State::kEnded;
    EXPECT_EQ(liveguard::describe(event),
              "motion #3 ended in gate: lasted 1.5s region=8,16 24x32 peak=12.5%");
}

}  // namespace
