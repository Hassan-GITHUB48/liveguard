#include "core/version.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <string_view>

namespace {

TEST(Version, IsSubstitutedByCMakeAsMajorMinorPatch) {
    EXPECT_EQ(liveguard::kVersion.find('@'), std::string_view::npos);
    EXPECT_EQ(std::ranges::count(liveguard::kVersion, '.'), 2);
}

}  // namespace
