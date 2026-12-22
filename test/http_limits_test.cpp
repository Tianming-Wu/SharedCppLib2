#include "httpserver.hpp"
#include "tcpclient.hpp"
#include <cassert>
#include <thread>

using namespace network;
using namespace std::chrono_literals;

int main() {
    const network_address local(ipv4{127, 0, 0, 1});
    http::server server(local, 0);
    for (uint16_t p = 43210; p < 43310; ++p) {
        try { server.start(p); break; }
        catch (const network_error&) { if (p == 43309) throw; }
    }
    auto pump = [&](auto finished) {
        const auto end = std::chrono::steady_clock::now() + 5s;
        do {
            server.tick();
            if (finished()) return;
            std::this_thread::sleep_for(1ms);
        } while (std::chrono::steady_clock::now() < end);
        assert(false);
    };
    auto send = [](tcp::client& client, const std::string& data) {
        assert(client.write(scl2::bytearray(data)) == data.size());
    };
    http::server_limits limits{.max_connections = 1, .max_total_buffered_bytes = 64};
    server.set_limits(limits);
    tcp::client first;
    assert(first.connect(local, server.port()));
    send(first, "GET ");
    pump([&] { return server.buffered_bytes() == 4; });
    tcp::client second;
    assert(second.connect(local, server.port()));
    server.tick();
    assert(server.connection_count() == 1);
    second.disconnect();
    first.disconnect();
    pump([&] { return !server.connection_count(); });
    assert(server.buffered_bytes() == 0);

    tcp::client full;
    assert(full.connect(local, server.port()));
    send(full, std::string(65, 'a'));
    pump([&] { return server.buffered_bytes() == 64; });
    pump([&] { return !server.connection_count(); });

    limits.header_timeout = 20ms;
    server.set_limits(limits);
    tcp::client idle;
    assert(idle.connect(local, server.port()));
    pump([&] { return server.connection_count() == 1; });
    pump([&] { return !server.connection_count(); });

    limits.header_timeout = 0ms;
    limits.body_timeout = 30ms;
    server.set_limits(limits);
    tcp::client body;
    assert(body.connect(local, server.port()));
    send(body, "POST / HTTP/1.1\r\nContent-Length: 4\r\n\r\nt");
    pump([&] { return server.buffered_bytes() != 0; });
    pump([&] { return !server.connection_count(); });
    assert(server.buffered_bytes() == 0);

    server.set_limits(http::server_limits::untrusted());
    const std::string payload(1024 * 1024, 'x');
    server.route(http::http_method::POST, "/", [&](const http::request& req) {
        assert(req.body == "test");
        return payload;
    });
    tcp::client client;
    assert(client.connect(local, server.port()));
    const std::string head = "POST / HTTP/1.1\r\nContent-Length: 4\r\n\r\n";
    send(client, head + "te");
    pump([&] { return server.buffered_bytes() == head.size() + 2; });
    send(client, "st");
    std::string received;
    pump([&] {
        if (client.available()) received += client.readAll().toStdString();
        const auto pos = received.find("\r\n\r\n");
        return pos != std::string::npos && received.size() >= pos + 4 + payload.size();
    });
    assert(received.substr(received.find("\r\n\r\n") + 4) == payload);
    server.stop();
    assert(server.buffered_bytes() == 0 && !server.connection_count());
}
