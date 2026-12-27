#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

#include "core/bounded_queue.hpp"

namespace liveguard {

struct Options {
    std::string url;
    std::size_t workers = 2;
    std::size_t queue_capacity = 8;
    OverflowPolicy overflow = OverflowPolicy::kDropOldest;
    std::uint16_t port = 8080;  // For the dashboard.
    std::string config_path{};  // Empty: detect motion anywhere in the frame.
    // Extra time per frame, to try out overload.
    std::chrono::milliseconds simulated_work{0};
    std::chrono::milliseconds stats_interval{2000};  // Not a flag: only tests change it.
};

inline constexpr const char* kUsage =
    "usage: liveguard <rtsp-url> [options]\n"
    "  --config FILE                  detection zones and thresholds (JSON)\n"
    "  --port N                       dashboard port on 127.0.0.1 (default 8080)\n"
    "  --workers N                    worker threads (default 2)\n"
    "  --queue-capacity N             frames waiting for a worker (default 8)\n"
    "  --overflow drop-oldest|block   when the queue is full (default drop-oldest)\n"
    "  --simulate-work-ms N           extra time per frame, to try out overload\n"
    "  --version\n";

// Parses the arguments after the program name. Throws std::invalid_argument on bad input.
Options parse_options(std::span<char* const> args);

}  // namespace liveguard
