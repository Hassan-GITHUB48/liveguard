#pragma once

#include <chrono>
#include <ctime>
#include <format>
#include <iostream>
#include <mutex>
#include <string>
#include <string_view>

namespace liveguard {

// Such as "16:34:17.443", in this computer's time zone, like the times on the dashboard.
// Uses localtime_r because Apple's standard library has no time zones for std::chrono yet.
inline std::string local_time(std::chrono::system_clock::time_point time) {
    const auto ms = std::chrono::floor<std::chrono::milliseconds>(time);
    const auto seconds = std::chrono::floor<std::chrono::seconds>(ms);
    const std::time_t since_epoch = std::chrono::system_clock::to_time_t(seconds);
    std::tm local{};
    localtime_r(&since_epoch, &local);
    return std::format("{:02}:{:02}:{:02}.{:03}", local.tm_hour, local.tm_min, local.tm_sec,
                       (ms - seconds).count());
}

// Writes one whole line to stderr, starting with the local time. The lock stops lines from
// different threads interleaving.
inline void log_line(std::string_view text) {
    const auto line = std::format("{} {}\n", local_time(std::chrono::system_clock::now()), text);
    static std::mutex mutex;
    const std::scoped_lock lock(mutex);
    std::clog << line;
}

}  // namespace liveguard
