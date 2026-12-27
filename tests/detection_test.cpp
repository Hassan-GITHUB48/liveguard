#include "app/detection.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

#include "test_clip.hpp"

namespace {

using liveguard::DetectionConfig;
using liveguard::MotionEvent;
using liveguard::testing::TestClip;

DetectionConfig left_and_right_zones() {
    DetectionConfig config;
    config.zones = {{.name = "left", .polygon = {{0, 0}, {0.5, 0}, {0.5, 1}, {0, 1}}},
                    {.name = "right", .polygon = {{0.5, 0}, {1, 0}, {1, 1}, {0.5, 1}}}};
    return config;
}

// Decoder, queue, workers, detector and tracker together: a bright 16x16 square appears in the
// left half at frame 10.
TEST(Detection, FindsAnObjectInTheRightZoneFromAStream) {
    const TestClip clip(20, [](int frame) {
        std::string luma(std::size_t{TestClip::kWidth} * TestClip::kHeight, '\x64');
        for (int y = 16; frame >= 10 && y < 32; ++y) {
            luma.replace(static_cast<std::size_t>(y) * TestClip::kWidth + 8, 16, 16, '\xC8');
        }
        return luma;
    });
    std::stop_source stop;
    std::vector<MotionEvent> events;  // The tracker calls the sink under its lock.
    liveguard::run_detection(
        stop.get_token(),
        {.url = clip.url(), .queue_capacity = 64, .overflow = liveguard::OverflowPolicy::kBlock},
        left_and_right_zones(), [&](const MotionEvent& event) {
            events.push_back(event);
            stop.request_stop();
        });

    ASSERT_EQ(events.size(), 2U);
    EXPECT_EQ(events[0].state, MotionEvent::State::kStarted);
    EXPECT_EQ(events[0].zone, "left");
    EXPECT_EQ(events[0].region, (liveguard::Region{.x = 8, .y = 16, .width = 16, .height = 16}));
    EXPECT_EQ(events[1].state, MotionEvent::State::kEnded) << "shutdown ends open events";
}

// The clip fades slowly from dark to light, then starts again dark when it is reopened. That jump
// between connections must not be reported as motion.
TEST(Detection, AReconnectIsNotMotion) {
    const TestClip clip(100);
    std::stop_source stop;
    std::atomic<int> events = 0;
    std::jthread timer([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));  // At least two connections.
        stop.request_stop();
    });
    const auto totals =
        liveguard::run_detection(stop.get_token(), {.url = clip.url()}, DetectionConfig{},
                                 [&](const MotionEvent&) { ++events; });
    EXPECT_GT(totals.queued, 99U) << "the test needs a reconnect to prove anything";
    EXPECT_EQ(events, 0);
}

}  // namespace
