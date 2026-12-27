#include "core/bounded_queue.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <future>
#include <memory>
#include <optional>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {

using namespace std::chrono_literals;
using liveguard::BoundedQueue;
using liveguard::OverflowPolicy;

TEST(BoundedQueue, IsFirstInFirstOutAcrossWrapAround) {
    BoundedQueue<int> queue(3, OverflowPolicy::kBlock);
    for (int i = 0; i < 10; ++i) {
        queue.push(2 * i);
        queue.push(2 * i + 1);
        EXPECT_EQ(queue.pop(), 2 * i);
        EXPECT_EQ(queue.pop(), 2 * i + 1);
    }
}

TEST(BoundedQueue, DropOldestKeepsTheNewestItemsInOrder) {
    BoundedQueue<int> queue(3, OverflowPolicy::kDropOldest);
    for (int i = 0; i < 8; ++i) {
        EXPECT_TRUE(queue.push(i));
    }
    EXPECT_EQ(queue.dropped(), 5U);
    EXPECT_EQ(queue.size(), 3U);
    EXPECT_EQ(queue.pop(), 5);
    EXPECT_EQ(queue.pop(), 6);
    EXPECT_EQ(queue.pop(), 7);
}

TEST(BoundedQueue, BlockWaitsForSpaceAndLosesNothing) {
    BoundedQueue<int> queue(1, OverflowPolicy::kBlock);
    queue.push(1);
    auto blocked = std::async(std::launch::async, [&] { return queue.push(2); });
    EXPECT_EQ(blocked.wait_for(50ms), std::future_status::timeout);

    EXPECT_EQ(queue.pop(), 1);
    EXPECT_TRUE(blocked.get());
    EXPECT_EQ(queue.pop(), 2);
    EXPECT_EQ(queue.dropped(), 0U);
}

TEST(BoundedQueue, CloseWakesABlockedProducer) {
    BoundedQueue<int> queue(1, OverflowPolicy::kBlock);
    queue.push(1);
    auto blocked = std::async(std::launch::async, [&] { return queue.push(2); });
    EXPECT_EQ(blocked.wait_for(50ms), std::future_status::timeout);
    queue.close();
    EXPECT_FALSE(blocked.get());
}

TEST(BoundedQueue, CloseWakesEveryBlockedConsumer) {
    BoundedQueue<int> queue(1, OverflowPolicy::kBlock);
    auto a = std::async(std::launch::async, [&] { return queue.pop(); });
    auto b = std::async(std::launch::async, [&] { return queue.pop(); });
    EXPECT_EQ(a.wait_for(50ms), std::future_status::timeout);
    queue.close();
    EXPECT_FALSE(a.get());
    EXPECT_FALSE(b.get());
}

TEST(BoundedQueue, QueuedItemsSurviveCloseButNewOnesAreRefused) {
    BoundedQueue<int> queue(2, OverflowPolicy::kDropOldest);
    queue.push(1);
    queue.close();
    EXPECT_FALSE(queue.push(2));
    EXPECT_EQ(queue.pop(), 1);
    EXPECT_EQ(queue.pop(), std::nullopt);
}

TEST(BoundedQueue, RejectsZeroCapacity) {
    EXPECT_THROW(BoundedQueue<int>(0, OverflowPolicy::kBlock), std::invalid_argument);
}

// Several producers and consumers hammer a tiny queue. Items are heap-allocated, so under TSan
// this also proves that ownership passes safely from one thread to another.
class BoundedQueueStress : public testing::TestWithParam<OverflowPolicy> {};

TEST_P(BoundedQueueStress, EveryItemIsDeliveredOnceOrCountedAsDropped) {
    constexpr int kProducers = 4;
    constexpr int kConsumers = 4;
    constexpr int kPerProducer = 20'000;
    constexpr int kTotal = kProducers * kPerProducer;
    BoundedQueue<std::unique_ptr<int>> queue(4, GetParam());
    std::vector<std::vector<int>> received(kConsumers);

    {
        std::vector<std::jthread> consumers;
        consumers.reserve(kConsumers);
        for (auto& mine : received) {
            consumers.emplace_back([&queue, &mine] {
                while (const auto item = queue.pop()) {
                    mine.push_back(**item);
                }
            });
        }
        {
            std::vector<std::jthread> producers;
            producers.reserve(kProducers);
            for (int p = 0; p < kProducers; ++p) {
                producers.emplace_back([&queue, p] {
                    for (int i = 0; i < kPerProducer; ++i) {
                        queue.push(std::make_unique<int>(p * kPerProducer + i));
                    }
                });
            }
        }
        queue.close();
    }

    std::vector<int> all;
    for (const auto& mine : received) {
        // Each consumer must see any one producer's items in the order they were pushed.
        std::vector<int> last(kProducers, -1);
        for (const int value : mine) {
            int& previous = last.at(static_cast<std::size_t>(value / kPerProducer));
            ASSERT_LT(previous, value);
            previous = value;
        }
        all.insert(all.end(), mine.begin(), mine.end());
    }
    std::ranges::sort(all);
    EXPECT_EQ(std::ranges::adjacent_find(all), all.end()) << "an item was delivered twice";
    EXPECT_EQ(all.size() + queue.dropped(), static_cast<std::size_t>(kTotal));

    if (GetParam() == OverflowPolicy::kBlock) {
        EXPECT_EQ(queue.dropped(), 0U);
    }
}

INSTANTIATE_TEST_SUITE_P(Policies, BoundedQueueStress,
                         testing::Values(OverflowPolicy::kDropOldest, OverflowPolicy::kBlock),
                         [](const auto& policy) {
                             return policy.param == OverflowPolicy::kBlock ? "Block" : "DropOldest";
                         });

}  // namespace
