#pragma once

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <map>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "core/percentile.hpp"

namespace liveguard::bench {

// "--name value" pairs from the command line.
class Args {
  public:
    explicit Args(std::map<std::string, std::string> values) : values_(std::move(values)) {}

    [[nodiscard]] std::string text(const std::string& name) const {
        const auto found = values_.find(name);
        if (found == values_.end()) {
            throw std::invalid_argument("--" + name + " is required");
        }
        return found->second;
    }
    [[nodiscard]] int number(const std::string& name) const {
        const std::string value = text(name);
        int result = 0;
        const char* end = value.data() + value.size();
        if (std::from_chars(value.data(), end, result).ptr != end || value.empty()) {
            throw std::invalid_argument("--" + name + " needs a number");
        }
        return result;
    }

  private:
    std::map<std::string, std::string> values_;
};

inline double to_us(Clock::duration d) {
    return std::chrono::duration<double, std::micro>(d).count();
}

inline double to_seconds(Clock::duration d) {
    return std::chrono::duration<double>(d).count();
}

inline nlohmann::json summarise(std::vector<Clock::duration> samples) {
    if (samples.empty()) {
        return nullptr;
    }
    std::ranges::sort(samples);
    return {{"samples", samples.size()},
            {"p50_us", to_us(percentile(samples, 50))},
            {"p95_us", to_us(percentile(samples, 95))},
            {"p99_us", to_us(percentile(samples, 99))},
            {"max_us", to_us(samples.back())}};
}

// Each runs one benchmark once and returns its numbers. bench/run.py repeats them.
nlohmann::json run_stream(const Args& args);  // A live stream: latency, drops and CPU.
nlohmann::json run_file(const Args& args);    // Decoding and detection at full speed.
nlohmann::json run_stage(const Args& args);   // Queue and workers only, fed from memory.
nlohmann::json run_detect(const Args& args);  // One detector on one thread.

}  // namespace liveguard::bench
