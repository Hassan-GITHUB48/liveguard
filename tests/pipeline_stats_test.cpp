#include "core/pipeline_stats.hpp"

#include <gtest/gtest.h>

namespace {

using namespace std::chrono_literals;

TEST(DescribeStats, IsReadable) {
    const liveguard::PipelineStats stats{.stream = {.frames = 24,
                                                    .fps = 12.0,
                                                    .decode_p50 = 400us,
                                                    .decode_p95 = 900us,
                                                    .decode_max = 1500us},
                                         .queue_depth = 3,
                                         .queue_capacity = 8,
                                         .processed = 240,
                                         .dropped = 5};
    EXPECT_EQ(liveguard::describe(stats),
              "fps=12.0 decode_ms p50=0.40 p95=0.90 max=1.50 queue=3/8 processed=240 dropped=5");
}

}  // namespace
