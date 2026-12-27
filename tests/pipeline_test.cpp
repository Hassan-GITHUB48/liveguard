#include "app/pipeline.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <stop_token>
#include <thread>

#include "test_clip.hpp"

namespace {

using namespace std::chrono_literals;
using liveguard::FramePair;
using liveguard::Options;
using liveguard::OverflowPolicy;
using liveguard::testing::TestClip;

class Pipeline : public testing::TestWithParam<OverflowPolicy> {};

// The clip is read at full speed and the workers are slow, so the queue overflows.
TEST_P(Pipeline, AccountsForEveryFrameUnderOverload) {
    const TestClip clip(100);
    const Options options{
        .url = clip.url(), .workers = 3, .queue_capacity = 4, .overflow = GetParam()};
    std::stop_source stop;
    std::atomic<int> seen = 0;

    const auto handle = [&](const FramePair& pair) {
        for (const auto& frame : {pair.previous, pair.current}) {
            EXPECT_EQ(frame->luma.size(), 64U * 48U);
            EXPECT_EQ(frame->luma.front(), frame->luma.back());  // Never a mix of two frames.
        }
        EXPECT_EQ(pair.current->sequence, pair.previous->sequence + 1);
        std::this_thread::sleep_for(5ms);
        if (++seen == 20) {
            stop.request_stop();
        }
    };
    const auto totals = liveguard::run_pipeline(stop.get_token(), options, [&] { return handle; });

    EXPECT_GE(totals.processed, 20U);
    EXPECT_EQ(totals.queued, totals.processed + totals.dropped);
    if (GetParam() == OverflowPolicy::kBlock) {
        EXPECT_EQ(totals.dropped, 0U);
    } else {
        EXPECT_GT(totals.dropped, 0U);
    }
}

INSTANTIATE_TEST_SUITE_P(Policies, Pipeline,
                         testing::Values(OverflowPolicy::kDropOldest, OverflowPolicy::kBlock),
                         [](const auto& policy) {
                             return policy.param == OverflowPolicy::kBlock ? "Block" : "DropOldest";
                         });

}  // namespace
