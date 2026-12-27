#include "app/pipeline.hpp"

#include <atomic>
#include <thread>
#include <utility>
#include <vector>

#include "core/bounded_queue.hpp"
#include "core/stream_stats.hpp"
#include "ingest/ingest_loop.hpp"
#include "ingest/luma.hpp"

namespace liveguard {
namespace {

// Lets the workers exit even if ingest throws. Otherwise joining them would hang forever.
class CloseOnExit {
  public:
    explicit CloseOnExit(BoundedQueue<FramePair>& queue) : queue_(queue) {}
    CloseOnExit(const CloseOnExit&) = delete;
    CloseOnExit& operator=(const CloseOnExit&) = delete;
    CloseOnExit(CloseOnExit&&) = delete;
    CloseOnExit& operator=(CloseOnExit&&) = delete;
    ~CloseOnExit() { queue_.close(); }

  private:
    BoundedQueue<FramePair>& queue_;
};

}  // namespace

PipelineTotals run_pipeline(const std::stop_token& stop, const Options& options,
                            const std::function<PairHandler()>& make_handler,
                            const StatsSink& on_stats, const PictureSink& on_picture) {
    const IngestConfig ingest{.url = options.url};
    BoundedQueue<FramePair> queue(options.queue_capacity, options.overflow);
    std::atomic<std::uint64_t> processed = 0;
    std::uint64_t queued = 0;

    // Closing the queue is the only shutdown signal the workers need. It also frees the ingest
    // thread if it is blocked in push().
    const std::stop_callback close_on_stop(stop, [&queue] { queue.close(); });

    std::vector<std::jthread> workers;
    workers.reserve(options.workers);
    for (std::size_t i = 0; i < options.workers; ++i) {
        workers.emplace_back([&queue, &processed, handle = make_handler()] {
            while (const auto pair = queue.pop()) {
                handle(*pair);
                ++processed;
            }
        });
    }

    const CloseOnExit close_on_exit(queue);  // After workers, so it runs before they are joined.

    FramePairer pairer;
    std::uint64_t sequence = 0;
    StreamStats stream_stats(options.stats_interval);
    run_ingest(stop, ingest, [&](const DecodedFrame& decoded) {
        auto pair = pairer.add(copy_luma(decoded, sequence++), decoded.starts_stream);
        if (pair && queue.push(std::move(*pair))) {
            ++queued;
        }
        on_picture(*decoded.picture);
        if (decoded.starts_stream) {
            stream_stats.reset();
        }
        if (const auto report = stream_stats.add(decoded.received_at, decoded.decoded_at)) {
            on_stats({.stream = *report,
                      .queue_depth = queue.size(),
                      .queue_capacity = options.queue_capacity,
                      .processed = processed,
                      .dropped = queue.dropped()});
        }
    });

    workers.clear();  // Joins. Stop was requested, so the queue is closed.
    return {.queued = queued, .processed = processed, .dropped = queue.dropped()};
}

}  // namespace liveguard
