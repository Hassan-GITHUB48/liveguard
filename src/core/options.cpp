#include "core/options.hpp"

#include <charconv>
#include <stdexcept>
#include <string_view>
#include <system_error>

namespace liveguard {
namespace {

unsigned parse_number(std::string_view flag, std::string_view text, unsigned min, unsigned max) {
    unsigned value = 0;
    const char* end = text.data() + text.size();
    const auto [parsed_to, error] = std::from_chars(text.data(), end, value);
    if (error != std::errc{} || parsed_to != end || value < min || value > max) {
        throw std::invalid_argument(std::string(flag) + " needs a number from " +
                                    std::to_string(min) + " to " + std::to_string(max));
    }
    return value;
}

OverflowPolicy parse_policy(std::string_view text) {
    if (text == "drop-oldest") {
        return OverflowPolicy::kDropOldest;
    }
    if (text == "block") {
        return OverflowPolicy::kBlock;
    }
    throw std::invalid_argument("--overflow must be drop-oldest or block");
}

}  // namespace

Options parse_options(std::span<char* const> args) {
    Options options;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view flag = args[i];
        if (!flag.starts_with("--")) {
            if (!options.url.empty()) {
                throw std::invalid_argument("only one stream URL is allowed");
            }
            options.url = flag;
            continue;
        }
        if (i + 1 == args.size()) {
            throw std::invalid_argument(std::string(flag) + " is unknown or needs a value");
        }
        const std::string_view value = args[++i];
        if (flag == "--config") {
            options.config_path = value;
        } else if (flag == "--port") {
            // Lower ports need root.
            options.port = static_cast<std::uint16_t>(parse_number(flag, value, 1024, 65535));
        } else if (flag == "--workers") {
            options.workers = parse_number(flag, value, 1, 64);
        } else if (flag == "--queue-capacity") {
            options.queue_capacity = parse_number(flag, value, 1, 1024);
        } else if (flag == "--overflow") {
            options.overflow = parse_policy(value);
        } else if (flag == "--simulate-work-ms") {
            options.simulated_work =
                std::chrono::milliseconds(parse_number(flag, value, 0, 10'000));
        } else {
            throw std::invalid_argument("unknown option " + std::string(flag));
        }
    }
    if (options.url.empty()) {
        throw std::invalid_argument("a stream URL is required");
    }
    return options;
}

}  // namespace liveguard
