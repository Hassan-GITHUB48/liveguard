#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <future>
#include <latch>
#include <string>
#include <thread>
#include <vector>

#include "core/pipeline_stats.hpp"
#include "core/snapshot.hpp"
#include "detect/detection_config.hpp"
#include "detect/event_tracker.hpp"

namespace liveguard {

// Serves the dashboard at "/" and pushes events and stats to every page connected to "/ws".
//
// One thread runs the event loop and owns all connections. publish() hands it a message and
// returns without waiting for the network, so a slow browser cannot delay detection.
class WebServer {
  public:
    // Listens on 127.0.0.1 only, because there is no login. Port 0 picks a free port. Throws
    // std::runtime_error if the port is taken. The page draws `zones` on the preview.
    explicit WebServer(std::uint16_t port, const std::vector<Zone>& zones = {});

    // Sends what was already published, closes every connection and joins the thread. All calls to
    // publish() must have returned, so join the threads that publish first.
    ~WebServer();

    WebServer(const WebServer&) = delete;
    WebServer& operator=(const WebServer&) = delete;
    WebServer(WebServer&&) = delete;
    WebServer& operator=(WebServer&&) = delete;

    // Safe to call from any thread.
    void publish(const MotionEvent& event);
    void publish(const PipelineStats& stats);
    // Unlike the others, a client that has not yet received everything before it misses this one.
    void publish(Snapshot snapshot);

    // Whether any page is open, so that nobody makes snapshots for no one. Safe from any thread.
    [[nodiscard]] bool has_viewers() const { return has_viewers_; }

    [[nodiscard]] std::uint16_t port() const { return port_; }

  private:
    struct LoopState;  // Everything that only the loop thread may touch.

    void run(std::uint16_t port, std::string zones, std::promise<std::uint16_t> listening);
    void post(std::function<void(LoopState&)> task);  // Runs `task` on the loop thread.

    LoopState* state_ = nullptr;  // Lives on the loop thread's stack, in run().
    std::uint16_t port_ = 0;
    std::atomic<bool> has_viewers_ = false;
    std::latch last_post_done_{1};
    std::jthread thread_;  // Last, so it is joined before the members it uses are destroyed.
};

}  // namespace liveguard
