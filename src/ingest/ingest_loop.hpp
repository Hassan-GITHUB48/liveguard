#pragma once

#include <chrono>
#include <functional>
#include <stop_token>
#include <string>

#include "ingest/video_stream.hpp"

namespace liveguard {

struct IngestConfig {
    std::string url;
    std::chrono::milliseconds timeout{5000};
    std::chrono::milliseconds backoff_initial{250};
    std::chrono::milliseconds backoff_max{8000};
    std::chrono::milliseconds report_interval{2000};
};

// Reads frames and passes each one to `on_frame`, reconnecting whenever the stream drops.
// Runs on the calling thread and returns only when stop is requested.
void run_ingest(const std::stop_token& stop, const IngestConfig& config,
                const std::function<void(const DecodedFrame&)>& on_frame);

}  // namespace liveguard
