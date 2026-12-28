#include "detect/motion_detector.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <memory>
#include <random>

namespace {

using liveguard::DetectionConfig;
using liveguard::Frame;
using liveguard::FramePair;
using liveguard::MotionDetector;
using liveguard::Region;

// A synthetic frame: flat grey, on which tests paint shapes.
class Canvas {
  public:
    explicit Canvas(int width = 160, int height = 80) {
        frame_.width = width;
        frame_.height = height;
        frame_.luma.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 100);
    }

    Canvas& fill(Region r, std::uint8_t value) {
        for (int y = r.y; y < r.y + r.height; ++y) {
            for (int x = r.x; x < r.x + r.width; ++x) {
                frame_.luma.at(static_cast<std::size_t>(y) *
                                   static_cast<std::size_t>(frame_.width) +
                               static_cast<std::size_t>(x)) = value;
            }
        }
        return *this;
    }

    [[nodiscard]] std::shared_ptr<const Frame> frame() const {
        return std::make_shared<const Frame>(frame_);
    }

  private:
    Frame frame_;
};

FramePair pair(const Canvas& previous, const Canvas& current) {
    return {.previous = previous.frame(), .current = current.frame()};
}

DetectionConfig left_and_right_zones() {
    DetectionConfig config;
    config.zones = {{.name = "left", .polygon = {{0, 0}, {0.5, 0}, {0.5, 1}, {0, 1}}},
                    {.name = "right", .polygon = {{0.5, 0}, {1, 0}, {1, 1}, {0.5, 1}}}};
    return config;
}

TEST(MotionDetector, SeesNothingInAStillScene) {
    MotionDetector detector{DetectionConfig{}};
    EXPECT_TRUE(detector.detect(pair(Canvas(), Canvas())).empty());
}

TEST(MotionDetector, ReportsWhereAndHowMuchChanged) {
    MotionDetector detector{DetectionConfig{}};
    const Region object{.x = 16, .y = 24, .width = 32, .height = 16};
    const auto motions = detector.detect(pair(Canvas(), Canvas().fill(object, 200)));

    ASSERT_EQ(motions.size(), 1U);
    EXPECT_EQ(motions[0].region, object);
    EXPECT_DOUBLE_EQ(motions[0].magnitude, 32.0 * 16 / (160 * 80));
}

TEST(MotionDetector, ThresholdIsExclusiveAndWorksInBothDirections) {
    MotionDetector detector{DetectionConfig{}};  // Threshold 25, background 100.
    const Region object{.x = 0, .y = 0, .width = 32, .height = 32};
    EXPECT_TRUE(detector.detect(pair(Canvas(), Canvas().fill(object, 125))).empty());
    EXPECT_FALSE(detector.detect(pair(Canvas(), Canvas().fill(object, 126))).empty());
    EXPECT_TRUE(detector.detect(pair(Canvas(), Canvas().fill(object, 75))).empty());
    EXPECT_FALSE(detector.detect(pair(Canvas(), Canvas().fill(object, 74))).empty());
}

TEST(MotionDetector, IgnoresScatteredNoise) {
    Canvas noisy;
    for (int y = 0; y < 80; y += 4) {
        for (int x = 0; x < 160; x += 4) {
            noisy.fill({.x = x, .y = y, .width = 1, .height = 1}, 255);
        }
    }
    MotionDetector detector{DetectionConfig{}};
    EXPECT_TRUE(detector.detect(pair(Canvas(), noisy)).empty());
}

// Counts pixels one by one, straight from the definition of a changed cell: at least 16 changed
// pixels. The detector counts many at once, so check that it agrees, also in cells cut short.
TEST(MotionDetector, AgreesWithCountingPixelByPixel) {
    constexpr int kWidth = 101;
    constexpr int kHeight = 53;
    constexpr std::size_t kColumns = 13;
    constexpr std::size_t kCells = kColumns * 7;
    std::minstd_rand random(1);
    MotionDetector detector{DetectionConfig{}};
    for (int round = 0; round < 50; ++round) {
        // A changed pixel differs by more than the threshold of 25. About a quarter of them do.
        Canvas current(kWidth, kHeight);
        std::array<int, kCells> changed{};  // Per cell.
        for (int y = 0; y < kHeight; ++y) {
            for (int x = 0; x < kWidth; ++x) {
                const int value = static_cast<int>(random() % 69) + 66;  // The background is 100.
                current.fill({.x = x, .y = y, .width = 1, .height = 1},
                             static_cast<std::uint8_t>(value));
                changed.at(static_cast<std::size_t>(y) / 8 * kColumns +
                           static_cast<std::size_t>(x) / 8) += std::abs(value - 100) > 25 ? 1 : 0;
            }
        }
        const auto expected =
            static_cast<std::size_t>(std::ranges::count_if(changed, [](int n) { return n >= 16; }));
        ASSERT_GT(expected, 0U);
        ASSERT_LT(expected, kCells);
        const auto motions = detector.detect(pair(Canvas(kWidth, kHeight), current));
        ASSERT_EQ(motions.size(), 1U);
        EXPECT_DOUBLE_EQ(motions[0].magnitude, static_cast<double>(expected) / kCells);
    }
}

TEST(MotionDetector, KeepsZonesApart) {
    MotionDetector detector(left_and_right_zones());
    const auto right = detector.detect(
        pair(Canvas(), Canvas().fill({.x = 120, .y = 40, .width = 16, .height = 16}, 200)));
    ASSERT_EQ(right.size(), 1U);
    EXPECT_EQ(right[0].zone, 1U);
    EXPECT_DOUBLE_EQ(right[0].magnitude, 16.0 * 16 / (80 * 80)) << "a fraction of the zone";

    // An object across the border counts in both zones, cut at the border.
    const auto both = detector.detect(
        pair(Canvas(), Canvas().fill({.x = 64, .y = 0, .width = 32, .height = 8}, 200)));
    ASSERT_EQ(both.size(), 2U);
    EXPECT_EQ(both[0].region, (Region{.x = 64, .y = 0, .width = 16, .height = 8}));
    EXPECT_EQ(both[1].region, (Region{.x = 80, .y = 0, .width = 16, .height = 8}));
}

TEST(MotionDetector, MasksOutEverythingOutsideAPolygon) {
    DetectionConfig config;  // The triangle below the diagonal from top left to bottom right.
    config.zones = {{.name = "triangle", .polygon = {{0, 0}, {1, 1}, {0, 1}}}};
    MotionDetector detector(config);
    const Region top_right{.x = 128, .y = 0, .width = 32, .height = 16};
    const Region bottom_left{.x = 0, .y = 64, .width = 32, .height = 16};
    EXPECT_TRUE(detector.detect(pair(Canvas(), Canvas().fill(top_right, 200))).empty());
    EXPECT_FALSE(detector.detect(pair(Canvas(), Canvas().fill(bottom_left, 200))).empty());
}

TEST(MotionDetector, HonoursTheMinimumMagnitude) {
    DetectionConfig config;
    config.zones[0].min_magnitude = 0.05;
    MotionDetector detector(config);
    const Region four_percent{.x = 0, .y = 0, .width = 32, .height = 16};
    const Region six_percent{.x = 0, .y = 0, .width = 48, .height = 16};
    EXPECT_TRUE(detector.detect(pair(Canvas(), Canvas().fill(four_percent, 200))).empty());
    EXPECT_FALSE(detector.detect(pair(Canvas(), Canvas().fill(six_percent, 200))).empty());
}

TEST(MotionDetector, HandlesSizesThatAreNotMultiplesOfTheCellAndChanges) {
    MotionDetector detector{DetectionConfig{}};
    detector.detect(pair(Canvas(), Canvas()));
    const Region all{.x = 0, .y = 0, .width = 101, .height = 53};
    const auto motions = detector.detect(pair(Canvas(101, 53), Canvas(101, 53).fill(all, 200)));
    ASSERT_EQ(motions.size(), 1U);
    EXPECT_EQ(motions[0].region, all) << "the region must not reach past the frame";
}

}  // namespace
