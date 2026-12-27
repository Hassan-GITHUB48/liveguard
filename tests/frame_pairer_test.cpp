#include <gtest/gtest.h>

#include "core/frame.hpp"

namespace {

using liveguard::Frame;
using liveguard::FramePairer;

Frame make_frame(std::uint64_t sequence, int width = 8) {
    return {.sequence = sequence,
            .received_at = {},
            .decoded_at = {},
            .width = width,
            .height = 8,
            .luma = std::vector<std::uint8_t>(static_cast<std::size_t>(width) * 8)};
}

TEST(FramePairer, JoinsEachFrameWithTheOneBefore) {
    FramePairer pairer;
    EXPECT_FALSE(pairer.add(make_frame(0), true));
    const auto first = pairer.add(make_frame(1), false).value();
    const auto second = pairer.add(make_frame(2), false).value();

    EXPECT_EQ(first.previous->sequence, 0U);
    EXPECT_EQ(first.current->sequence, 1U);
    EXPECT_EQ(second.previous, first.current) << "the frame should be shared, not copied";
    EXPECT_EQ(second.current->sequence, 2U);
}

TEST(FramePairer, NeverPairsAcrossAReconnect) {
    FramePairer pairer;
    pairer.add(make_frame(0), true);
    EXPECT_FALSE(pairer.add(make_frame(1), true));
    EXPECT_TRUE(pairer.add(make_frame(2), false));
}

TEST(FramePairer, NeverPairsAcrossAResolutionChange) {
    FramePairer pairer;
    pairer.add(make_frame(0, 8), true);
    EXPECT_FALSE(pairer.add(make_frame(1, 16), false));
    EXPECT_TRUE(pairer.add(make_frame(2, 16), false));
}

}  // namespace
