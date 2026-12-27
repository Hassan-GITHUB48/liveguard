#pragma once

#include <algorithm>
#include <chrono>

namespace liveguard {

// Exponential backoff between reconnect attempts: initial, 2x, 4x, ... up to max.
class Backoff {
  public:
    Backoff(std::chrono::milliseconds initial, std::chrono::milliseconds max)
        : initial_(initial), max_(max), next_(std::min(initial, max)) {}

    std::chrono::milliseconds next() {
        const auto delay = next_;
        next_ = std::min(next_ * 2, max_);
        return delay;
    }

    void reset() { next_ = std::min(initial_, max_); }

  private:
    std::chrono::milliseconds initial_;
    std::chrono::milliseconds max_;
    std::chrono::milliseconds next_;
};

}  // namespace liveguard
