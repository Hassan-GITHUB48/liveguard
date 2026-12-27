#include "ingest/ingest_loop.hpp"

#include <condition_variable>
#include <format>
#include <mutex>

#include "core/backoff.hpp"
#include "core/log.hpp"

namespace liveguard {
namespace {

// Like sleep_for, but a stop request ends it at once.
void sleep_unless_stopped(const std::stop_token& stop, std::chrono::milliseconds duration) {
    std::mutex mutex;
    std::condition_variable_any wakeup;
    std::unique_lock lock(mutex);
    wakeup.wait_for(lock, stop, duration, [] { return false; });
}

std::string to_line(const StreamReport& report) {
    const auto ms = [](Clock::duration d) {
        return std::chrono::duration<double, std::milli>(d).count();
    };
    return std::format("fps={:.1f} frames={} decode_ms p50={:.2f} p95={:.2f} max={:.2f}",
                       report.fps, report.frames, ms(report.decode_p50), ms(report.decode_p95),
                       ms(report.decode_max));
}

}  // namespace

void run_ingest(const std::stop_token& stop, const IngestConfig& config,
                const std::function<void(const DecodedFrame&)>& on_frame) {
    Backoff backoff(config.backoff_initial, config.backoff_max);

    while (!stop.stop_requested()) {
        try {
            VideoStream stream(config.url, stop, config.timeout);
            // The URL is never logged, because camera URLs often contain a password.
            log_line("connected: " + stream.description());

            StreamStats stats(config.report_interval);
            while (const auto frame = stream.next()) {
                if (const auto report = stats.add(frame->received_at, frame->decoded_at)) {
                    log_line(to_line(*report));
                }
                on_frame(*frame);
                // Reset only after a usable frame, not on connect: a server can accept us and
                // send nothing, or send a format that on_frame rejects.
                backoff.reset();
            }
        } catch (const StreamError& error) {
            if (stop.stop_requested()) {
                return;
            }
            const auto delay = backoff.next();
            log_line(std::format("{}; reconnecting in {} ms", error.what(), delay.count()));
            sleep_unless_stopped(stop, delay);
        }
    }
}

}  // namespace liveguard
