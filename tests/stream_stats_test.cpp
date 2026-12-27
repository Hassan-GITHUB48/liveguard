#include "core/stream_stats.hpp"

#include <gtest/gtest.h>

namespace {

using namespace std::chrono_literals;
using liveguard::Clock;
using liveguard::StreamStats;

TEST(StreamStats, ReportsFpsAndDecodePercentilesOncePerInterval) {
    StreamStats stats(1s);
    const Clock::time_point start{};
    EXPECT_FALSE(stats.add(start, start));

    // 100 frames, 10 ms apart, with decode times of 1..100 us.
    for (int i = 1; i < 100; ++i) {
        const auto decoded = start + i * 10ms;
        EXPECT_FALSE(stats.add(decoded - i * 1us, decoded));
    }
    const auto report = stats.add(start + 1s - 100us, start + 1s);

    ASSERT_TRUE(report);
    EXPECT_EQ(report->frames, 100U);
    EXPECT_DOUBLE_EQ(report->fps, 100.0);
    EXPECT_EQ(report->decode_p50, 50us);
    EXPECT_EQ(report->decode_p95, 95us);
    EXPECT_EQ(report->decode_max, 100us);
}

TEST(StreamStats, EachIntervalStartsEmpty) {
    StreamStats stats(1s);
    const Clock::time_point start{};
    stats.add(start, start);
    ASSERT_TRUE(stats.add(start, start + 1s));  // A 1 s decode time, in the first window only.

    const auto report = stats.add(start + 2s - 1ms, start + 2s);
    ASSERT_TRUE(report);
    EXPECT_EQ(report->frames, 1U);
    EXPECT_EQ(report->decode_max, 1ms);
}

TEST(StreamStats, ResetDropsTheGapAcrossAReconnect) {
    StreamStats stats(1s);
    const Clock::time_point start{};
    stats.add(start, start);
    stats.reset();
    EXPECT_FALSE(stats.add(start + 60s, start + 60s));
}

}  // namespace
