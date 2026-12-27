#include "core/log.hpp"

#include <gtest/gtest.h>

#include <sstream>
#include <string>
#include <thread>

namespace {

TEST(Log, LinesFromTwoThreadsStayWhole) {
    std::ostringstream captured;
    auto* original = std::clog.rdbuf(captured.rdbuf());
    const auto write_lines = [](std::string_view text) {
        for (int i = 0; i < 500; ++i) {
            liveguard::log_line(text);
        }
    };
    {
        const std::jthread a(write_lines, "aaaaaaaa");
        const std::jthread b(write_lines, "bbbbbbbb");
    }
    std::clog.rdbuf(original);

    std::istringstream lines(captured.str());
    int count = 0;
    for (std::string line; std::getline(lines, line); ++count) {
        EXPECT_TRUE(line == "aaaaaaaa" || line == "bbbbbbbb") << line;
    }
    EXPECT_EQ(count, 1000);
}

}  // namespace
