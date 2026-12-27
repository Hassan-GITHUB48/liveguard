#include <pthread.h>

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <exception>
#include <format>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>

#include "app/detection.hpp"
#include "core/log.hpp"
#include "core/options.hpp"
#include "core/pipeline_stats.hpp"
#include "core/version.hpp"
#include "detect/detection_config.hpp"
#include "detect/event_tracker.hpp"
#include "ingest/ffmpeg_ptr.hpp"
#include "ingest/snapshot_thread.hpp"
#include "server/web_server.hpp"

namespace {

int run(std::span<char*> args) {
    if (args.size() == 2 && std::string_view(args[1]) == "--version") {
        std::cout << "liveguard " << liveguard::kVersion << " (FFmpeg " << av_version_info()
                  << ")\n";
        return EXIT_SUCCESS;
    }
    const auto options = liveguard::parse_options(args.subspan(1));
    const auto config = options.config_path.empty()
                            ? liveguard::DetectionConfig{}
                            : liveguard::load_detection_config(options.config_path);

    // Block the signals before starting any thread, since threads inherit the mask. They then
    // arrive only at sigwait below, as ordinary code rather than in a signal handler.
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &signals, nullptr);

    // Destroyed in reverse order: the pipeline joins its threads first, which reports the last
    // events, then the snapshot thread stops, and only then does the server send what is left and
    // close its connections.
    liveguard::WebServer server(options.port, config.zones);
    liveguard::log_line(std::format("dashboard at http://127.0.0.1:{}", server.port()));

    liveguard::SnapshotThread snapshots(
        std::chrono::seconds(1),
        [&server](liveguard::Snapshot snapshot) { server.publish(std::move(snapshot)); });

    av_log_set_level(AV_LOG_FATAL);  // We report stream errors ourselves.
    const std::jthread pipeline([&](const std::stop_token& stop) {
        const auto totals = liveguard::run_detection(
            stop, options, config,
            [&server](const liveguard::MotionEvent& event) {
                if (event.state != liveguard::MotionEvent::State::kOngoing) {
                    liveguard::log_line(liveguard::describe(event));
                }
                server.publish(event);
            },
            [&server](const liveguard::PipelineStats& stats) {
                liveguard::log_line(liveguard::describe(stats));
                server.publish(stats);
            },
            [&server, &snapshots](const AVFrame& picture) {
                if (server.has_viewers()) {
                    snapshots.offer(picture);
                }
            });
        liveguard::log_line(std::format("total queued={} processed={} dropped={}", totals.queued,
                                        totals.processed, totals.dropped));
    });

    int signal = 0;
    sigwait(&signals, &signal);
    liveguard::log_line("stopping");
    return EXIT_SUCCESS;  // ~jthread requests stop and joins, then ~WebServer runs.
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return run(std::span(argv, static_cast<std::size_t>(argc)));
    } catch (const std::invalid_argument& error) {
        std::cerr << "error: " << error.what() << '\n' << liveguard::kUsage;
        return EXIT_FAILURE;
    } catch (const std::exception& error) {
        std::cerr << "fatal: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
