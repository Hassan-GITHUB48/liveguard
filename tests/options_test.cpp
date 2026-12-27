#include "core/options.hpp"

#include <gtest/gtest.h>

#include <initializer_list>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace std::chrono_literals;
using liveguard::Options;
using liveguard::OverflowPolicy;

Options parse(std::initializer_list<const char*> words) {
    std::vector<std::string> storage(words.begin(), words.end());
    std::vector<char*> args;
    args.reserve(storage.size());
    for (auto& word : storage) {
        args.push_back(word.data());
    }
    return liveguard::parse_options(args);
}

TEST(Options, DefaultsFavourLowLatency) {
    const auto options = parse({"rtsp://cam"});
    EXPECT_EQ(options.url, "rtsp://cam");
    EXPECT_EQ(options.port, 8080);
    EXPECT_EQ(options.workers, 2U);
    EXPECT_EQ(options.queue_capacity, 8U);
    EXPECT_EQ(options.overflow, OverflowPolicy::kDropOldest);
}

TEST(Options, ReadsEveryFlagInAnyOrder) {
    const auto options =
        parse({"--workers", "4", "--overflow", "block", "rtsp://cam", "--queue-capacity", "16",
               "--simulate-work-ms", "250", "--config", "zones.json", "--port", "9000"});
    EXPECT_EQ(options.url, "rtsp://cam");
    EXPECT_EQ(options.workers, 4U);
    EXPECT_EQ(options.queue_capacity, 16U);
    EXPECT_EQ(options.overflow, OverflowPolicy::kBlock);
    EXPECT_EQ(options.simulated_work, 250ms);
    EXPECT_EQ(options.config_path, "zones.json");
    EXPECT_EQ(options.port, 9000);
}

TEST(Options, RejectsBadInput) {
    EXPECT_THROW(parse({}), std::invalid_argument);
    EXPECT_THROW(parse({"a", "b"}), std::invalid_argument);
    EXPECT_THROW(parse({"a", "--workers"}), std::invalid_argument);
    EXPECT_THROW(parse({"a", "--workers", "0"}), std::invalid_argument);
    EXPECT_THROW(parse({"a", "--workers", "-1"}), std::invalid_argument);
    EXPECT_THROW(parse({"a", "--workers", "2x"}), std::invalid_argument);
    EXPECT_THROW(parse({"a", "--port", "80"}), std::invalid_argument);
    EXPECT_THROW(parse({"a", "--port", "65536"}), std::invalid_argument);
    EXPECT_THROW(parse({"a", "--overflow", "newest"}), std::invalid_argument);
    EXPECT_THROW(parse({"a", "--colour", "red"}), std::invalid_argument);
}

}  // namespace
