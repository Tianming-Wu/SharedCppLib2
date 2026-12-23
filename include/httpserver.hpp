/*
    HTTP Server module as part of the network library.
    Tianming Wu <https://github.com/Tianming-Wu> 2026.2.15

    This module provides an HTTP protocol layer on top of TCP server,
    similar to QHttpServer, with request parsing, routing, and response building.

    Note that this is an individual link target and is not included in the main
    network library by default.
    You don't need to link network module separately when using http server module.
*/

#pragma once

#include "tcpserver.hpp"
#include "http.hpp"

#include <functional>
#include <chrono>
#include <map>
#include <string>
#include <memory>
#include <cstddef>

namespace network::http {

class server;

/// @brief HTTP route handler function type
/// Takes a request and returns a response body (status and headers can be set separately)
using route_handler = std::function<std::string(const request&)>;

struct server_limits {
    std::size_t max_connections = std::size_t(-1);
    std::size_t max_total_buffered_bytes = std::size_t(-1);
    // Zero disables a timeout. Timeouts are checked on tick().
    std::chrono::milliseconds header_timeout{}, body_timeout{}, idle_timeout{}, write_timeout{};

    static constexpr server_limits untrusted() {
        using namespace std::chrono_literals;
        return {128, 64u << 20, 10s, 60s, 30s, 60s};
    }
};

/// @brief HTTP server that handles HTTP protocol on top of TCP
class server {
public:
    server();
    server(uint16_t port);
    server(network_address address, uint16_t port);
    ~server();

    /// @brief Start the HTTP server
    void start();
    void start(uint16_t port);
    
    /// @brief Stop the HTTP server
    void stop();

    /// @brief Register a route handler for a specific path and method
    /// @param method HTTP method (GET, POST, etc.)
    /// @param path URL path (e.g., "/api/users")
    /// @param handler Function to handle the request
    void route(http_method method, const std::string& path, route_handler handler);

    /// @brief Process one iteration of the server loop (accept connections, handle requests)
    /// @return Number of new clients accepted, or -1 if not running
    int tick();

    void set_limits(const server_limits& limits) { m_limits = limits; }
    std::size_t buffered_bytes() const noexcept { return m_buffered; }
    std::size_t connection_count() const noexcept { return m_clients.size(); }
    uint16_t port() const;
    network_address address() const;

private:
    /// @brief Handle incoming data from a TCP client
    void handleClient(tcp::client_id id);

    tcp::server m_tcp_server;
    std::map<std::pair<http_method, std::string>, route_handler> m_routes;
    using clock = std::chrono::steady_clock;
    struct client_state {
        clock::time_point started = clock::now(), active = started;
        std::string buffer;
        std::size_t body_start = 0, expected = 0, sent = 0;
        bool writing = false;
    };
    std::map<tcp::client_id, client_state> m_clients;
    std::size_t m_buffered = 0;
    server_limits m_limits;
    void close(tcp::client_id id);
    void reply(tcp::client_id id, const response& resp);
    void flush(tcp::client_id id);

    static constexpr std::size_t max_header_size = 64u * 1024u;
    static constexpr std::size_t max_body_size = 8u * 1024u * 1024u;
};

} // namespace network::http
