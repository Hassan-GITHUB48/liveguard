#include <pthread.h>

#include <csignal>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <span>
#include <string_view>
#include <thread>

#include "core/log.hpp"
#include "core/version.hpp"
#include "ingest/ingest_loop.hpp"

namespace {

int run(std::span<char*> args) {
    if (args.size() != 2) {
        std::cerr << "usage: liveguard <rtsp-url> | --version\n";
        return EXIT_FAILURE;
    }
    const std::string_view argument = args[1];
    if (argument == "--version") {
        std::cout << "liveguard " << liveguard::kVersion << " (FFmpeg " << av_version_info()
                  << ")\n";
        return EXIT_SUCCESS;
    }

    // Block the signals before starting any thread, since threads inherit the mask. They then
    // arrive only at sigwait below, as ordinary code rather than in a signal handler.
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &signals, nullptr);

    av_log_set_level(AV_LOG_FATAL);  // We report stream errors ourselves.
    const liveguard::IngestConfig config{.url = std::string(argument)};
    const std::jthread ingest([&config](const std::stop_token& stop) {
        liveguard::run_ingest(stop, config, [](const liveguard::DecodedFrame&) {});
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
    } catch (const std::exception& error) {
        std::cerr << "fatal: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
