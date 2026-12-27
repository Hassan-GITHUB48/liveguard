#include <pthread.h>

#include <csignal>
#include <cstdlib>
#include <exception>
#include <format>
#include <iostream>
#include <span>
#include <stdexcept>
#include <string_view>
#include <thread>

#include "app/pipeline.hpp"
#include "core/log.hpp"
#include "core/options.hpp"
#include "core/version.hpp"
#include "ingest/ffmpeg_ptr.hpp"

namespace {

int run(std::span<char*> args) {
    if (args.size() == 2 && std::string_view(args[1]) == "--version") {
        std::cout << "liveguard " << liveguard::kVersion << " (FFmpeg " << av_version_info()
                  << ")\n";
        return EXIT_SUCCESS;
    }
    const auto options = liveguard::parse_options(args.subspan(1));

    // Block the signals before starting any thread, since threads inherit the mask. They then
    // arrive only at sigwait below, as ordinary code rather than in a signal handler.
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &signals, nullptr);

    av_log_set_level(AV_LOG_FATAL);  // We report stream errors ourselves.
    const std::jthread pipeline([&options](const std::stop_token& stop) {
        const auto totals = liveguard::run_pipeline(stop, options, [&](const liveguard::Frame&) {
            std::this_thread::sleep_for(options.simulated_work);  // Phase 3: detection.
        });
        liveguard::log_line(std::format("total queued={} processed={} dropped={}", totals.queued,
                                        totals.processed, totals.dropped));
    });

    int signal = 0;
    sigwait(&signals, &signal);
    liveguard::log_line("stopping");
    return EXIT_SUCCESS;  // ~jthread requests stop and joins.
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
