#include <cstdlib>
#include <exception>
#include <iostream>
#include <map>
#include <span>
#include <stdexcept>
#include <string>

#include "bench.hpp"
#include "ingest/ffmpeg_ptr.hpp"

namespace {

using liveguard::bench::Args;

nlohmann::json run(std::span<char*> argv) {
    if (argv.size() < 2) {
        throw std::invalid_argument(
            "usage: liveguard_bench stream|file|stage|detect [--name value]...");
    }
    std::map<std::string, std::string> values;
    for (std::size_t i = 2; i + 1 < argv.size(); i += 2) {
        values[std::string(argv[i]).substr(2)] = argv[i + 1];
    }
    const Args args(values);
    const std::string name = argv[1];
    if (name == "stream") {
        return liveguard::bench::run_stream(args);
    }
    if (name == "file") {
        return liveguard::bench::run_file(args);
    }
    if (name == "stage") {
        return liveguard::bench::run_stage(args);
    }
    if (name == "detect") {
        return liveguard::bench::run_detect(args);
    }
    throw std::invalid_argument("unknown benchmark " + name);
}

}  // namespace

// Prints one line of JSON. Use bench/run.py to run everything.
int main(int argc, char** argv) {
    av_log_set_level(AV_LOG_FATAL);
    try {
        std::cout << run(std::span(argv, static_cast<std::size_t>(argc))).dump() << '\n';
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
