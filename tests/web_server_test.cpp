#include "server/web_server.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "web_client.hpp"

namespace {

using liveguard::Clock;
using liveguard::MotionEvent;
using liveguard::PipelineStats;
using liveguard::Snapshot;
using liveguard::WebServer;
using liveguard::testing::WebClient;
using nlohmann::json;
using State = liveguard::MotionEvent::State;

MotionEvent event(std::uint64_t id, State state, std::string zone = "gate") {
    return {.id = id,
            .state = state,
            .zone = std::move(zone),
            .first_motion = Clock::now(),
            .last_motion = Clock::now(),
            .region = {},
            .peak_magnitude = 0.1};
}

// Becomes a WebSocket and takes the zones, which every client gets first.
void join(WebClient& client) {
    ASSERT_TRUE(client.upgrade().starts_with("HTTP/1.1 101"));
    ASSERT_EQ(json::parse(client.next_message().payload).at("type"), "zones");
}

TEST(WebServer, ServesTheDashboard) {
    const WebServer server(0);
    WebClient client(server.port());
    const auto headers = client.get("/");
    EXPECT_TRUE(headers.starts_with("HTTP/1.1 200 OK")) << headers;
    EXPECT_NE(headers.find("Content-Type: text/html; charset=utf-8"), std::string::npos);
    EXPECT_EQ(client.read(15), "<!doctype html>");

    EXPECT_TRUE(WebClient(server.port()).get("/other").starts_with("HTTP/1.1 404"));
}

TEST(WebServer, PushesEventsAndStatsToEveryClient) {
    WebServer server(0);
    WebClient a(server.port());
    WebClient b(server.port());
    join(a);
    join(b);

    server.publish(event(7, State::kStarted));
    server.publish(PipelineStats{.processed = 42});
    for (WebClient* client : {&a, &b}) {
        const auto first = json::parse(client->next_message().payload);
        EXPECT_EQ(first.at("id"), 7);
        EXPECT_EQ(first.at("state"), "started");
        EXPECT_EQ(json::parse(client->next_message().payload).at("processed"), 42);
    }
}

TEST(WebServer, ANewClientFirstGetsTheEventsStillOpen) {
    WebServer server(0);
    server.publish(event(1, State::kStarted));
    server.publish(event(2, State::kStarted));
    server.publish(event(1, State::kEnded));

    WebClient client(server.port());
    join(client);
    server.publish(event(3, State::kStarted));
    EXPECT_EQ(json::parse(client.next_message().payload).at("id"), 2);
    EXPECT_EQ(json::parse(client.next_message().payload).at("id"), 3);
}

// The page is on localhost, but any website can ask the browser to connect here.
TEST(WebServer, RefusesPagesFromOtherSites) {
    const WebServer server(0);
    for (const char* origin : {"https://evil.example", "http://localhost.evil.example", "null"}) {
        WebClient client(server.port());
        const auto response = client.upgrade("Origin: " + std::string(origin) + "\r\n");
        EXPECT_TRUE(response.starts_with("HTTP/1.1 403")) << origin;
    }
    for (const char* origin : {"http://localhost:8080", "http://127.0.0.1:8080"}) {
        WebClient client(server.port());
        const auto response = client.upgrade("Origin: " + std::string(origin) + "\r\n");
        EXPECT_TRUE(response.starts_with("HTTP/1.1 101")) << origin;
    }
}

TEST(WebServer, ReportsAPortInUse) {
    const WebServer first(0);
    EXPECT_THROW(WebServer(first.port()), std::runtime_error);
}

TEST(WebServer, ShutdownDeliversTheLastEventThenSaysGoodbye) {
    std::optional<WebServer> server(std::in_place, std::uint16_t{0});
    WebClient client(server->port());
    join(client);
    server->publish(event(1, State::kEnded));
    server.reset();  // Joins, so this also shows that a connected client cannot block shutdown.

    EXPECT_EQ(json::parse(client.next_message().payload).at("state"), "ended");
    const auto goodbye = client.next_message();
    EXPECT_EQ(goodbye.opcode, 8);
    EXPECT_EQ(goodbye.payload.substr(0, 2), "\x03\xE9");  // Close code 1001: going away.
    EXPECT_EQ(client.drain(), 0U);
}

TEST(WebServer, DisconnectsAClientThatStopsReading) {
    WebServer server(0);
    WebClient slow(server.port(), 4096);
    join(slow);
    constexpr std::size_t kMessages = 3000;
    const std::string zone(10'000, 'z');  // 30 MB in total, more than any socket buffer.
    for (std::size_t i = 0; i < kMessages; ++i) {
        server.publish(event(1, State::kEnded, zone));
    }
    // A second client shows that the server still works, and that it has sent all of the above.
    WebClient healthy(server.port());
    join(healthy);
    server.publish(PipelineStats{.processed = 1});
    EXPECT_EQ(json::parse(healthy.next_message().payload).at("processed"), 1);

    EXPECT_LT(slow.drain(), kMessages * zone.size());
}

TEST(WebServer, SendsTheZonesAndThenSnapshots) {
    WebServer server(0, {{.name = "gate", .polygon = {{0, 0}, {0.5, 0}, {0.5, 1}}}});
    EXPECT_FALSE(server.has_viewers());
    {
        WebClient client(server.port());
        client.upgrade();
        EXPECT_EQ(json::parse(client.next_message().payload), json::parse(R"({
            "type": "zones", "zones": [{"name": "gate", "polygon": [[0, 0], [0.5, 0], [0.5, 1]]}]
        })"));
        EXPECT_TRUE(server.has_viewers());

        const std::string jpeg("\xFF\xD8\0\xFF\xD9", 5);
        server.publish(Snapshot{.width = 1920, .height = 1080, .jpeg = jpeg});
        EXPECT_EQ(json::parse(client.next_message().payload),
                  json::parse(R"({"type": "snapshot", "width": 1920, "height": 1080})"));
        const auto picture = client.next_message();
        EXPECT_EQ(picture.opcode, 2);
        EXPECT_EQ(picture.payload, jpeg);
    }
    for (int i = 0; i < 500 && server.has_viewers(); ++i) {  // The server notices soon after.
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    EXPECT_FALSE(server.has_viewers());
}

TEST(WebServer, ASlowClientMissesSnapshotsButNoEvents) {
    WebServer server(0);
    WebClient slow(server.port(), 4096);
    join(slow);
    constexpr int kSnapshots = 100;
    const std::string jpeg(300'000, 'j');  // 30 MB in total, more than any socket buffer.
    for (int i = 0; i < kSnapshots; ++i) {
        server.publish(Snapshot{.width = 1, .height = 1, .jpeg = jpeg});
    }
    server.publish(event(1, State::kStarted));

    int received = 0;
    auto message = slow.next_message();
    while (json::parse(message.payload).at("type") == "snapshot") {
        ASSERT_EQ(slow.next_message().payload, jpeg);  // Whole, even though it was sent in parts.
        ++received;
        message = slow.next_message();
    }
    EXPECT_EQ(json::parse(message.payload).at("id"), 1);
    EXPECT_GE(received, 1);
    EXPECT_LT(received, kSnapshots);
}

TEST(WebServer, AcceptsMessagesFromManyThreads) {
    constexpr int kThreads = 4;
    constexpr int kPerThread = 250;
    WebServer server(0);
    WebClient client(server.port());
    join(client);
    {
        std::vector<std::jthread> workers;
        workers.reserve(kThreads);
        for (int t = 0; t < kThreads; ++t) {
            workers.emplace_back([&server] {
                for (int i = 0; i < kPerThread; ++i) {
                    server.publish(PipelineStats{});
                }
            });
        }
        for (int i = 0; i < kThreads * kPerThread; ++i) {
            ASSERT_EQ(client.next_message().opcode, 1);
        }
    }
}

// Looks for leaks and crashes at shutdown. It rarely hits the race that last_post_done_ prevents,
// because the gap inside defer() is so short.
TEST(WebServer, StartsAndStopsRepeatedly) {
    for (int i = 0; i < 200; ++i) {
        WebServer server(0);
        std::jthread worker([&server] { server.publish(PipelineStats{}); });
        worker.join();
    }
}

}  // namespace
