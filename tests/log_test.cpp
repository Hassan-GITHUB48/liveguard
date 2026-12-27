#include "core/log.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <ctime>
#include <sstream>
#include <string>
#include <string_view>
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
        ASSERT_EQ(line.size(), std::string_view("12:34:56.789 aaaaaaaa").size()) << line;
        const auto text = line.substr(line.find(' ') + 1);
        EXPECT_TRUE(text == "aaaaaaaa" || text == "bbbbbbbb") << line;
    }
    EXPECT_EQ(count, 1000);
}

TEST(Log, TimesAreInTheLocalTimeZone) {
    const char* original = std::getenv("TZ");
    const std::string saved = original == nullptr ? "" : original;
    setenv("TZ", "TEST-05:30", 1);  // POSIX counts west, so this is UTC+05:30.
    tzset();
    const auto noon = std::chrono::sys_days{std::chrono::January / 2 / 2027} +
                      std::chrono::hours(12) + std::chrono::milliseconds(7);
    EXPECT_EQ(liveguard::local_time(noon), "17:30:00.007");
    if (original == nullptr) {
        unsetenv("TZ");
    } else {
        setenv("TZ", saved.c_str(), 1);
    }
    tzset();
}

}  // namespace
