#include "tcpserver.hpp"

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstring>

extern int _n_sock;

namespace network::tcp {



server_client_handler::server_client_handler(server &srv, client_info &info)
    : m_server(srv), m_client_info(info)
{
}

bool server_client_handler::readable()
{
    if (m_client_info.socket == invalid_socket) {
        return false;
    }

    fd_set readset;
    FD_ZERO(&readset);
    FD_SET(m_client_info.socket, &readset);

    timeval tv;
    tv.tv_sec = 0;
    tv.tv_usec = 0;

#ifdef OS_WINDOWS
    int ret = ::select(0, &readset, nullptr, nullptr, &tv);
#else
    int ret = ::select(m_client_info.socket + 1, &readset, nullptr, nullptr, &tv);
#endif
    return ret > 0 && FD_ISSET(m_client_info.socket, &readset);
}

size_t server_client_handler::available()
{
    if (m_client_info.socket == invalid_socket) {
        return 0;
    }

#ifdef OS_WINDOWS
    u_long bytes = 0;
    if (::ioctlsocket(m_client_info.socket, FIONREAD, &bytes) != 0) {
        return 0;
    }
    return static_cast<size_t>(bytes);
#else
    int bytes = 0;
    if (::ioctl(m_client_info.socket, FIONREAD, &bytes) != 0) {
        return 0;
    }
    return static_cast<size_t>(bytes);
#endif
}

scl2::bytearray server_client_handler::read(size_t bytes)
{
    if (m_client_info.socket == invalid_socket || bytes == 0) {
        return scl2::bytearray();
    }

    std::vector<std::byte> buffer(bytes);
    int received = ::recv(
        m_client_info.socket,
        reinterpret_cast<char*>(buffer.data()),
        static_cast<int>(bytes),
        0
    );
    if (received <= 0) {
        if (m_client_info.socket != invalid_socket) {
            close_socket(m_client_info.socket);
            m_client_info.socket = invalid_socket;
        }
        return scl2::bytearray();
    }
    return scl2::bytearray(buffer.data(), static_cast<size_t>(received));
}

scl2::bytearray server_client_handler::readAll()
{
    size_t bytes = available();
    if (bytes == 0) {
        // select() also reports an orderly peer shutdown as readable. Probe it
        // without allowing a blocking accepted socket to stall the server.
        if (readable()) return read(1);
        return scl2::bytearray();
    }
    return read(bytes < size_t(64u * 1024u) ? bytes : size_t(64u * 1024u));
}

size_t server_client_handler::write(const scl2::bytearray &data)
{
    if (m_client_info.socket == invalid_socket || data.empty()) {
        return 0;
    }

    return write_some({reinterpret_cast<const char*>(data.data()), data.size()});
}

size_t server_client_handler::write_some(std::string_view bytes)
{
    if (!valid() || bytes.empty()) return 0;
    int flags = 0;
#ifdef MSG_NOSIGNAL
    flags = MSG_NOSIGNAL;
#endif
    const int sent = ::send(m_client_info.socket, bytes.data(),
                            static_cast<int>((std::min<size_t>)(bytes.size(), INT_MAX)), flags);
    if (sent > 0) return static_cast<size_t>(sent);
#ifdef OS_WINDOWS
    const int error = WSAGetLastError();
    if (error == WSAEWOULDBLOCK || error == WSAEINTR) return 0;
#else
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) return 0;
#endif
    close_socket(m_client_info.socket);
    m_client_info.socket = invalid_socket;
    return 0;
}

bool server_client_handler::valid()
{
    return m_client_info.socket != invalid_socket;
}

auto server_client_handler::lock() -> std::unique_lock<std::mutex>
{
    return std::unique_lock<std::mutex>(m_client_info.mutex);
}



server::server()
    : m_address(), m_port(0)
{
    init();
}

server::server(uint16_t port)
    : m_address(), m_port(port)
{
    init();
}

server::server(network_address address, uint16_t port)
    : m_address(address), m_port(port)
{
    init();
}

server::~server()
{
    stop();
}

void server::start()
{
    start(m_port);
}

void server::start(uint16_t port)
{
    if(port != m_port) {
        m_port = port;
    }

    if (m_port == 0) {
        throw network_error("Invalid port");
    }

    if (m_listen_socket != invalid_socket) {
        stop();
    }

    socket_t listen_socket = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listen_socket == invalid_socket) {
        throw network_error("Failed to create socket");
    }

    int opt = 1;
    ::setsockopt(
        listen_socket,
        SOL_SOCKET,
        SO_REUSEADDR,
        reinterpret_cast<const char*>(&opt),
        sizeof(opt)
    );

    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(m_port);

    if (m_address.type == network_address::kind::unspecified) {
        // No address given: listen on every IPv4 interface.
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        m_address = network_address(ipv4{ 0, 0, 0, 0 });
    } else {
        if (m_address.type != network_address::kind::ipv4) {
#ifdef OS_WINDOWS
            ::closesocket(listen_socket);
#else
            ::close(listen_socket);
#endif
            throw network_error("The server address must be an IPv4 address");
        }
        addr.sin_addr.s_addr = htonl(m_address.to_ipv4().to_uint32());
    }

    if (
#ifdef OS_WINDOWS
        ::bind(listen_socket, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR
#else
        ::bind(listen_socket, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == -1
#endif
    ) {
#ifdef OS_WINDOWS
        ::closesocket(listen_socket);
#else
        ::close(listen_socket);
#endif
        throw network_error("Failed to bind socket");
    }

    if (
#ifdef OS_WINDOWS
        ::listen(listen_socket, SOMAXCONN) == SOCKET_ERROR
#else
        ::listen(listen_socket, SOMAXCONN) == -1
#endif
    ) {
#ifdef OS_WINDOWS
        ::closesocket(listen_socket);
#else
        ::close(listen_socket);
#endif
        throw network_error("Failed to listen on socket");
    }

#ifdef OS_WINDOWS
    u_long non_blocking = 1;
    ::ioctlsocket(listen_socket, FIONBIO, &non_blocking);
#else
    int non_blocking = 1;
    ::ioctl(listen_socket, FIONBIO, &non_blocking);
#endif

    m_listen_socket = listen_socket;
    m_running = true;
}

void server::stop()
{
    auto guard = lock();

    for (auto& [id, info] : m_clients) {
        if (info.socket != invalid_socket) {
#ifdef OS_WINDOWS
            ::closesocket(info.socket);
#else
            ::close(info.socket);
#endif
            info.socket = invalid_socket;
        }
    }
    m_clients.clear();

    if (m_listen_socket != invalid_socket) {
#ifdef OS_WINDOWS
        ::closesocket(m_listen_socket);
#else
        ::close(m_listen_socket);
#endif
        m_listen_socket = invalid_socket;
    }

    m_running = false;
}

uint16_t server::port() const { return m_port; }
network_address server::address() const { return m_address; }

bool server::closeClient(client_id id)
{
    auto guard = lock();
    const auto it = m_clients.find(id);
    if (it == m_clients.end()) return false;

    if (it->second.socket != invalid_socket) {
        close_socket(it->second.socket);
        it->second.socket = invalid_socket;
    }
    m_clients.erase(it);
    return true;
}

std::string server::hostname(size_t max_length)
{
    std::string name;
    name.resize(max_length);
    if (gethostname(name.data(), static_cast<int>(max_length)) == -1) {
        throw network_error("Failed to get hostname");
    }
    name.resize(std::char_traits<char>::length(name.c_str()));
    return name;
}

std::vector<client_id> server::clients()
{
    // collect client IDs
    std::vector<client_id> ids;
    for (const auto& [id, info] : m_clients) {
        ids.push_back(id);
    }
    return ids;
}

server_client_handler server::selectClient(client_id &id)
{
    return server_client_handler(*this, m_clients[id]);
}

auto server::lock() -> std::unique_lock<std::mutex>
{
    return std::unique_lock<std::mutex>(m_mutex);
}

int server::tick()
{
    if (!m_running || m_listen_socket == invalid_socket) {
        return -1;
    }

    {
        auto guard = lock();
        for (auto it = m_clients.begin(); it != m_clients.end();) {
            if (it->second.socket == invalid_socket) {
                it = m_clients.erase(it);
                continue;
            }

            fd_set readset;
            FD_ZERO(&readset);
            FD_SET(it->second.socket, &readset);
            timeval tv{};
#ifdef OS_WINDOWS
            const int ready = ::select(0, &readset, nullptr, nullptr, &tv);
#else
            const int ready = ::select(it->second.socket + 1, &readset, nullptr, nullptr, &tv);
#endif
            if (ready <= 0 || !FD_ISSET(it->second.socket, &readset)) {
                ++it;
                continue;
            }

            char probe = 0;
            const int received = ::recv(it->second.socket, &probe, 1, MSG_PEEK);
            bool closed = received == 0;
            if (received < 0) {
#ifdef OS_WINDOWS
                const int error = ::WSAGetLastError();
                closed = error != WSAEWOULDBLOCK && error != WSAEINPROGRESS;
#else
                closed = errno != EAGAIN && errno != EWOULDBLOCK;
#endif
            }
            if (closed) {
                close_socket(it->second.socket);
                it = m_clients.erase(it);
            } else {
                ++it;
            }
        }
    }

    sockaddr_in client_addr;
    std::memset(&client_addr, 0, sizeof(client_addr));
#ifdef OS_WINDOWS
    int addr_len = sizeof(client_addr);
    socket_t client_socket = ::accept(m_listen_socket, reinterpret_cast<sockaddr*>(&client_addr), &addr_len);
#else
    socklen_t addr_len = sizeof(client_addr);
    socket_t client_socket = ::accept(m_listen_socket, reinterpret_cast<sockaddr*>(&client_addr), &addr_len);
#endif

    if (client_socket == invalid_socket) {
        return 0; // no pending connections
    }

#ifdef OS_WINDOWS
    u_long non_blocking = 1;
    ::ioctlsocket(client_socket, FIONBIO, &non_blocking);
#else
    int non_blocking = 1;
    ::ioctl(client_socket, FIONBIO, &non_blocking);
#endif

#ifndef OS_WINDOWS
    if (client_socket >= FD_SETSIZE) {
        close_socket(client_socket);
        return 0;
    }
#endif
    client_id new_id;
    do {
        new_id = m_next_client_id;
        m_next_client_id = new_id == INT_MAX ? 1 : new_id + 1;
    } while (m_clients.count(new_id));
    auto [it, inserted] = m_clients.try_emplace(new_id);
    it->second.id = new_id;
    it->second.socket = client_socket;
    it->second.addr = client_addr;
    return 1;
}

} // namespace network::tcp
