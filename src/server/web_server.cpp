#include "server/web_server.hpp"

#include <App.h>

#include <exception>
#include <format>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>

#include "server/dashboard.hpp"
#include "server/messages.hpp"

namespace liveguard {
namespace {

struct NoUserData {};
using Socket = uWS::WebSocket<false, true, NoUserData>;

// Per client. Enough for one snapshot, which is well below this, and hundreds of messages.
constexpr unsigned kMaxUnsentBytes = 1024 * 1024;
constexpr int kGoingAway = 1001;  // WebSocket close code for a server shutdown.

// Browsers let any website open a WebSocket to localhost, so accept only pages served from this
// machine. Programs that are not browsers send no Origin.
bool is_local(std::string_view origin) {
    return origin.empty() || origin.starts_with("http://127.0.0.1:") ||
           origin.starts_with("http://localhost:");
}

}  // namespace

struct WebServer::LoopState {
    LoopState(std::string zones_message, std::atomic<bool>& viewers)
        : zones(std::move(zones_message)), has_viewers(viewers) {}

    uWS::Loop* loop = uWS::Loop::get();  // Belongs to the thread that calls get().
    uWS::App app;
    std::unordered_set<Socket*> clients;
    const std::string zones;
    std::map<std::uint64_t, std::string> open_events;  // By id, for pages opened mid-event.
    std::atomic<bool>& has_viewers;

    void add_routes();
    void broadcast(std::string_view message);
    void broadcast_snapshot(std::string_view header, std::string_view jpeg);
    void close();
};

void WebServer::LoopState::add_routes() {
    app.get("/", [](auto* response, auto* /*request*/) {
        response->writeHeader("Content-Type", "text/html; charset=utf-8")->end(kDashboardHtml);
    });
    app.ws<NoUserData>(
        "/ws", {
                   // A client that stops reading is disconnected, not sent some messages and not
                   // others. The page then reconnects and gets the events that are still open.
                   .maxBackpressure = kMaxUnsentBytes,
                   .closeOnBackpressureLimit = true,
                   .upgrade =
                       [](auto* response, auto* request, us_socket_context_t* context) {
                           if (!is_local(request->getHeader("origin"))) {
                               response->writeStatus("403 Forbidden")->end();
                               return;
                           }
                           response->template upgrade<NoUserData>(
                               {}, request->getHeader("sec-websocket-key"),
                               request->getHeader("sec-websocket-protocol"),
                               request->getHeader("sec-websocket-extensions"), context);
                       },
                   .open =
                       [this](Socket* client) {
                           clients.insert(client);
                           has_viewers = true;
                           client->send(zones, uWS::TEXT);
                           for (const auto& [id, message] : open_events) {
                               client->send(message, uWS::TEXT);
                           }
                       },
                   .close =
                       [this](Socket* client, int /*code*/, std::string_view /*reason*/) {
                           clients.erase(client);
                           has_viewers = !clients.empty();
                       },
               });
}

void WebServer::LoopState::broadcast(std::string_view message) {
    for (Socket* client : clients) {
        client->send(message, uWS::TEXT);
    }
}

void WebServer::LoopState::broadcast_snapshot(std::string_view header, std::string_view jpeg) {
    for (Socket* client : clients) {
        // An old picture is worthless, so do not queue pictures for a slow client.
        if (client->getBufferedAmount() == 0) {
            client->send(header, uWS::TEXT);
            client->send(jpeg, uWS::BINARY);
        }
    }
}

void WebServer::LoopState::close() {
    // end() calls the close handler, which would change `clients` while we iterate over it.
    for (Socket* client : std::exchange(clients, {})) {
        client->end(kGoingAway, "LiveGuard is stopping");
    }
    app.close();  // With no sockets left, the loop's run() returns.
}

WebServer::WebServer(std::uint16_t port, const std::vector<Zone>& zones) {
    std::promise<std::uint16_t> listening;
    auto result = listening.get_future();
    thread_ = std::jthread(
        [this, port, message = to_json(zones), promise = std::move(listening)]() mutable {
            run(port, std::move(message), std::move(promise));
        });
    port_ = result.get();  // Rethrows if the server could not listen.
}

WebServer::~WebServer() {
    post([](LoopState& state) { state.close(); });
    last_post_done_.count_down();
}

void WebServer::run(std::uint16_t port, std::string zones, std::promise<std::uint16_t> listening) {
    LoopState state(std::move(zones), has_viewers_);
    state.add_routes();

    us_listen_socket_t* listener = nullptr;
    // Without "exclusive", a second LiveGuard could share the port and take half the connections.
    state.app.listen("127.0.0.1", port, LIBUS_LISTEN_EXCLUSIVE_PORT,
                     [&](us_listen_socket_t* socket) { listener = socket; });
    if (listener == nullptr) {
        listening.set_exception(std::make_exception_ptr(std::runtime_error(
            std::format("cannot listen on port {}; is it already in use?", port))));
        return;
    }

    state_ = &state;
    listening.set_value(static_cast<std::uint16_t>(
        us_socket_local_port(0, reinterpret_cast<us_socket_t*>(listener))));
    state.loop->run();

    // defer() queues the task, then wakes the loop. The loop can already be awake and run the
    // closing task in between, so wait until defer() has returned before freeing the loop.
    last_post_done_.wait();
}

void WebServer::post(std::function<void(LoopState&)> task) {
    // defer() is the only function in uWebSockets that other threads may call.
    state_->loop->defer([state = state_, task = std::move(task)] { task(*state); });
}

void WebServer::publish(const MotionEvent& event) {
    const bool is_open = event.state != MotionEvent::State::kEnded;
    post([id = event.id, is_open, message = to_json(event, ClockPair::now())](LoopState& state) {
        if (is_open) {
            state.open_events[id] = message;
        } else {
            state.open_events.erase(id);
        }
        state.broadcast(message);
    });
}

void WebServer::publish(const PipelineStats& stats) {
    post([message = to_json(stats)](LoopState& state) { state.broadcast(message); });
}

void WebServer::publish(Snapshot snapshot) {
    post([header = to_json(snapshot), jpeg = std::move(snapshot.jpeg)](LoopState& state) {
        state.broadcast_snapshot(header, jpeg);
    });
}

}  // namespace liveguard
