#include "app/pipeline.hpp"

#include <atomic>
#include <format>
#include <thread>
#include <vector>

#include "core/bounded_queue.hpp"
#include "core/log.hpp"
#include "ingest/ingest_loop.hpp"
#include "ingest/luma.hpp"

namespace liveguard {
namespace {

// Lets the workers exit even if ingest throws. Otherwise joining them would hang forever.
class CloseOnExit {
  public:
    explicit CloseOnExit(BoundedQueue<Frame>& queue) : queue_(queue) {}
    CloseOnExit(const CloseOnExit&) = delete;
    CloseOnExit& operator=(const CloseOnExit&) = delete;
    CloseOnExit(CloseOnExit&&) = delete;
    CloseOnExit& operator=(CloseOnExit&&) = delete;
    ~CloseOnExit() { queue_.close(); }

  private:
    BoundedQueue<Frame>& queue_;
};

}  // namespace

PipelineTotals run_pipeline(const std::stop_token& stop, const Options& options,
                            const std::function<void(const Frame&)>& process) {
    const IngestConfig ingest{.url = options.url};
    BoundedQueue<Frame> queue(options.queue_capacity, options.overflow);
    std::atomic<std::uint64_t> processed = 0;
    std::uint64_t queued = 0;

    // Closing the queue is the only shutdown signal the workers need. It also frees the ingest
    // thread if it is blocked in push().
    const std::stop_callback close_on_stop(stop, [&queue] { queue.close(); });

    std::vector<std::jthread> workers;
    workers.reserve(options.workers);
    for (std::size_t i = 0; i < options.workers; ++i) {
        workers.emplace_back([&] {
            while (const auto frame = queue.pop()) {
                process(*frame);
                ++processed;
            }
        });
    }

    const CloseOnExit close_on_exit(queue);  // After workers, so it runs before they are joined.

    auto next_report = Clock::now() + ingest.report_interval;
    run_ingest(stop, ingest, [&](const DecodedFrame& decoded) {
        if (queue.push(copy_luma(decoded, queued))) {
            ++queued;
        }
        if (Clock::now() >= next_report) {
            next_report = Clock::now() + ingest.report_interval;
            log_line(std::format("queue={}/{} processed={} dropped={}", queue.size(),
                                 options.queue_capacity, processed.load(), queue.dropped()));
        }
    });

    workers.clear();  // Joins. Stop was requested, so the queue is closed.
    return {.queued = queued, .processed = processed, .dropped = queue.dropped()};
}

}  // namespace liveguard
