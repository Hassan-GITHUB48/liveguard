#pragma once

#include <iostream>
#include <mutex>
#include <string_view>

namespace liveguard {

// Writes one whole line to stderr. The lock stops lines from different threads interleaving.
inline void log_line(std::string_view text) {
    static std::mutex mutex;
    const std::scoped_lock lock(mutex);
    std::clog << text << '\n';
}

}  // namespace liveguard
