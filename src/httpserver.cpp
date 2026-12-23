#include "httpserver.hpp"
#include <algorithm>

namespace network::http {

server::server()
    : m_tcp_server()
{
}

server::server(uint16_t port)
    : m_tcp_server(port)
{
}

server::server(network_address address, uint16_t port)
    : m_tcp_server(address, port)
{
}

server::~server()
{
    stop();
}

void server::start()
{
    stop();
    m_tcp_server.start();
}

void server::start(uint16_t port)
{
    stop();
    m_tcp_server.start(port);
}

void server::stop()
{
    m_tcp_server.stop();
    m_clients.clear();
    m_buffered = 0;
}

void server::route(http_method method, const std::string& path, route_handler handler)
{
    m_routes[{method, path}] = handler;
}

int server::tick()
{
    const int accepted = m_tcp_server.tick();
    const auto live = m_tcp_server.clients();
    // TCP can reap a peer before HTTP sees EOF. clients() follows the TCP map order.
    for (auto it = m_clients.begin(); it != m_clients.end();) {
        if (std::binary_search(live.begin(), live.end(), it->first)) { ++it; continue; }
        m_buffered -= it->second.buffer.size();
        it = m_clients.erase(it);
    }
    for (auto id : live) {
        if (!m_clients.count(id) && m_clients.size() >= m_limits.max_connections) {
            m_tcp_server.closeClient(id);
            continue;
        }
        auto& state = m_clients[id];
        const auto now = clock::now();
        const auto timeout = state.writing ? m_limits.write_timeout :
            state.body_start ? m_limits.body_timeout : m_limits.header_timeout;
        if ((timeout.count() > 0 && now - state.started >= timeout) ||
            (m_limits.idle_timeout.count() > 0 && now - state.active >= m_limits.idle_timeout) ||
            m_buffered > m_limits.max_total_buffered_bytes || m_clients.size() > m_limits.max_connections) {
            close(id);
        } else if (state.writing) flush(id);
        else handleClient(id);
    }
    return accepted;
}

void server::close(tcp::client_id id)
{
    m_tcp_server.closeClient(id);
    const auto it = m_clients.find(id);
    if (it == m_clients.end()) return;
    m_buffered -= it->second.buffer.size();
    m_clients.erase(it);
}

void server::flush(tcp::client_id id)
{
    auto& state = m_clients.at(id);
    auto handler = m_tcp_server.selectClient(id);
    const auto sent = handler.write_some(std::string_view(state.buffer).substr(state.sent));
    if (sent) state.active = clock::now();
    state.sent += sent;
    if (!handler.valid() || state.sent == state.buffer.size()) close(id);
}

void server::reply(tcp::client_id id, const response& resp)
{
    auto& state = m_clients.at(id);
    const auto other = m_buffered - state.buffer.size();
    if (other > m_limits.max_total_buffered_bytes ||
        resp.body.size() > m_limits.max_total_buffered_bytes - other) return close(id);
    auto bytes = resp.serialize();
    if (bytes.size() > m_limits.max_total_buffered_bytes - other) return close(id);
    state.buffer = std::move(bytes);
    m_buffered = other + state.buffer.size();
    state.started = state.active = clock::now();
    state.writing = true;
    flush(id);
}

uint16_t server::port() const
{
    return m_tcp_server.port();
}

network_address server::address() const
{
    return m_tcp_server.address();
}

void server::handleClient(tcp::client_id id)
{
    auto handler = m_tcp_server.selectClient(id);
    
    if (!handler.valid()) return close(id);
    if (!handler.readable()) return;

    auto& state = m_clients.at(id);
    auto& buffer = state.buffer;
    const auto room = m_limits.max_total_buffered_bytes - m_buffered;
    if (!room) return close(id);
    const auto data = handler.read((std::min)({room, size_t(65536), (std::max)(size_t(1), handler.available())}));
    if (data.empty()) return close(id);
    const auto search = buffer.size() > 3 ? buffer.size() - 3 : 0;
    buffer.append(reinterpret_cast<const char*>(data.data()), data.size());
    m_buffered += data.size();
    state.active = clock::now();

    const auto reject = [&](http_status status, const char* text) {
        reply(id, response::make_text(status, text));
    };
    if (!state.body_start) {
        const auto end = buffer.find("\r\n\r\n", search);
        if (end == std::string::npos) {
            if (buffer.size() >= max_header_size)
                reject(http_status::PAYLOAD_TOO_LARGE, "Request headers too large");
            return;
        }
        if (end + 4 > max_header_size)
            return reject(http_status::PAYLOAD_TOO_LARGE, "Request headers too large");
        state.body_start = end + 4;
        state.started = state.active;
        try {
            const auto head = request::deserialize(buffer.substr(0, state.body_start));
            for (const auto& [name, value] : head.headers) {
                if (name.size() != 17) continue;
                auto lower = name;
                for (char& c : lower) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
                if (lower == "transfer-encoding")
                    return reject(http_status::BAD_REQUEST, "Transfer-Encoding is not supported");
            }
            state.expected = head.get_content_length();
        } catch (const std::exception&) {
            return reject(http_status::BAD_REQUEST, "Bad Request");
        }
    }
    const auto received = buffer.size() - state.body_start;
    if (state.expected > max_body_size || received > max_body_size)
        return reject(http_status::PAYLOAD_TOO_LARGE, "Request body too large");
    if (received < state.expected) return;

    // Parse the full request only once, after the last body fragment.
    const auto req = request::deserialize(buffer);
    const auto route = m_routes.find({req.method, req.path});
    if (route == m_routes.end())
        return reply(id, response::make_text(http_status::NOT_FOUND, "Not Found: " + req.path));

    response resp;
    try {
        resp = response::make_text(http_status::OK, route->second(req));
    } catch (const std::exception&) {
        resp = response::make_text(http_status::INTERNAL_SERVER_ERROR, "Internal Server Error");
    }
    if (m_clients.count(id)) reply(id, resp);
}

} // namespace network::http
