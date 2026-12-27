#pragma once

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>

namespace liveguard::testing {

// Just enough HTTP and WebSocket over a plain socket to test the server from outside. Reads fail
// after 5 s, so a test that waits for a message that never comes does not hang.
class WebClient {
  public:
    // A small `receive_buffer` (in bytes) makes it easy to be a slow client.
    explicit WebClient(std::uint16_t port, int receive_buffer = 0)
        : socket_(socket(AF_INET, SOCK_STREAM, 0)) {
        const timeval timeout{.tv_sec = 5, .tv_usec = 0};
        setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
        if (receive_buffer > 0) {
            setsockopt(socket_, SOL_SOCKET, SO_RCVBUF, &receive_buffer, sizeof(receive_buffer));
        }
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (connect(socket_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
            close(socket_);
            throw std::runtime_error("cannot connect");
        }
    }
    WebClient(const WebClient&) = delete;
    WebClient& operator=(const WebClient&) = delete;
    WebClient(WebClient&&) = delete;
    WebClient& operator=(WebClient&&) = delete;
    ~WebClient() { close(socket_); }

    // Sends a GET request and returns the response headers.
    std::string get(const std::string& path, const std::string& headers = "") {
        const std::string request =
            "GET " + path + " HTTP/1.1\r\nHost: localhost\r\n" + headers + "\r\n";
        if (send(socket_, request.data(), request.size(), 0) !=
            static_cast<ssize_t>(request.size())) {
            throw std::runtime_error("cannot send");
        }
        std::string response;
        while (!response.ends_with("\r\n\r\n")) {
            response += read(1);
        }
        return response;
    }

    // Asks to become a WebSocket. Returns the response headers.
    std::string upgrade(const std::string& headers = "") {
        return get("/ws",
                   "Connection: Upgrade\r\nUpgrade: websocket\r\nSec-WebSocket-Version: 13\r\n"
                   "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n" +
                       headers);
    }

    struct Message {
        int opcode;  // 1 is text, 2 is binary, 8 is close.
        std::string payload;
    };
    Message next_message() {
        const std::string header = read(2);
        std::size_t size = static_cast<unsigned char>(header[1]);
        if (size >= 126) {  // The real length follows in 2 bytes, or in 8 after a 127.
            const std::string extended = read(size == 126 ? 2 : 8);
            size = 0;
            for (const char byte : extended) {
                size = size << 8U | static_cast<unsigned char>(byte);
            }
        }
        return {.opcode = header[0] & 0x0F, .payload = read(size)};
    }

    // Reads until the server closes the connection. Returns the number of bytes, or throws on
    // timeout.
    std::size_t drain() {
        std::array<char, 4096> buffer{};
        std::size_t total = 0;
        while (true) {
            const ssize_t count = recv(socket_, buffer.data(), buffer.size(), 0);
            if (count == 0 || (count < 0 && errno == ECONNRESET)) {
                return total;
            }
            if (count < 0) {
                throw std::runtime_error("the server did not close the connection");
            }
            total += static_cast<std::size_t>(count);
        }
    }

    std::string read(std::size_t size) {
        std::string data(size, '\0');
        if (recv(socket_, data.data(), size, MSG_WAITALL) != static_cast<ssize_t>(size)) {
            throw std::runtime_error("connection closed or timed out");
        }
        return data;
    }

  private:
    int socket_;
};

}  // namespace liveguard::testing
