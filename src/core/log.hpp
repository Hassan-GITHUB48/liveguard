#pragma once

#include <chrono>
#include <format>
#include <iostream>
#include <mutex>
#include <string_view>

namespace liveguard {

// Writes one whole line to stderr, starting with the UTC time. The lock stops lines from different
// threads interleaving.
inline void log_line(std::string_view text) {
    const auto now =
        std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    const auto line = std::format("{:%H:%M:%S} {}\n", now, text);
    static std::mutex mutex;
    const std::scoped_lock lock(mutex);
    std::clog << line;
}

}  // namespace liveguard
