#include "core/backoff.hpp"

#include <gtest/gtest.h>

namespace {

using namespace std::chrono_literals;

TEST(Backoff, DoublesUpToTheMaximum) {
    liveguard::Backoff backoff(100ms, 500ms);
    EXPECT_EQ(backoff.next(), 100ms);
    EXPECT_EQ(backoff.next(), 200ms);
    EXPECT_EQ(backoff.next(), 400ms);
    EXPECT_EQ(backoff.next(), 500ms);
    EXPECT_EQ(backoff.next(), 500ms);
}

TEST(Backoff, ResetStartsAgainFromTheInitialDelay) {
    liveguard::Backoff backoff(100ms, 500ms);
    backoff.next();
    backoff.next();
    backoff.reset();
    EXPECT_EQ(backoff.next(), 100ms);
}

}  // namespace
