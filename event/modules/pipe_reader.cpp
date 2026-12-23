#include "pipe_reader.hpp"
#include "pipe.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace scl2::pipe::detail {

// Both pipe endpoints already drain this buffer first in read()/readAll().
// Keep the overlapped probe private and preserve message boundaries.
struct read_access {
    HANDLE pipe;
    bytearray& buffer;
    bool& incomplete;
    bool& broken;
    HANDLE cancel[2]{};
    size_t count;

    template<class Connection>
    explicit read_access(Connection& c)
        : pipe(to_handle<HANDLE>(c.m_pipe)), buffer(c.m_read_buffer),
          incomplete(c.m_message_incomplete), broken(c.m_broken),
          count(c.appendCancelEvents(cancel, 0)) {}
};

} // namespace scl2::pipe::detail

namespace scl2::event {

struct pipe_reader::operation {
    scl2::pipe::detail::read_access endpoint;
    OVERLAPPED io{};
    std::byte first{};
    DWORD error = ERROR_SUCCESS;
    bool pending = false;
    std::vector<std::shared_ptr<void>> watches;

    template<class Connection>
    explicit operation(Connection& c) : endpoint(c) {
        endpoint.buffer.reserve(1);
        io.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }

    void complete(DWORD status, DWORD bytes) {
        if (status == ERROR_MORE_DATA) bytes = static_cast<DWORD>(io.InternalHigh);
        if ((status == ERROR_SUCCESS || status == ERROR_MORE_DATA) && bytes) {
            endpoint.buffer.append(first);
            endpoint.incomplete = status == ERROR_MORE_DATA;
            return;
        }
        error = status ? status : ERROR_NO_DATA;
        if (error == ERROR_BROKEN_PIPE || error == ERROR_PIPE_NOT_CONNECTED)
            endpoint.broken = true;
    }

    void arm() {
        if (endpoint.buffer.empty()) {
            DWORD bytes = 0;
            DWORD status = ReadFile(endpoint.pipe, &first, 1, &bytes, &io)
                ? ERROR_SUCCESS : GetLastError();
            if (status == ERROR_IO_PENDING) {
                pending = true;
                return;
            }
            complete(status, bytes);
        }
        // Immediate reads still notify on a later loop turn.
        SetEvent(io.hEvent);
    }

    void settle(bool cancel) {
        watches.clear();
        if (!pending) return;
        if (cancel) CancelIoEx(endpoint.pipe, &io);
        // A cancellation can race with success. Preserve a byte already read.
        DWORD bytes = 0;
        DWORD status = GetOverlappedResult(endpoint.pipe, &io, &bytes, TRUE)
            ? ERROR_SUCCESS : GetLastError();
        pending = false;
        complete(status, bytes);
    }

    ~operation() {
        settle(true);
        if (io.hEvent) CloseHandle(io.hEvent);
    }
};

pipe_reader::pipe_reader(object* parent) : object(parent) {}
pipe_reader::~pipe_reader() = default;

template<class Connection>
bool pipe_reader::begin(Connection& connection)
{
    requireOwner();
    if (active() || !connection.valid() || connection.cancelled()) return false;
    auto op = std::make_unique<operation>(connection);
    if (!op->io.hEvent) return false;
    auto watch = [&](HANDLE handle, bool cancel) {
        auto token = event_loop::current()->watch(handle, [this, cancel] { finish(cancel); });
        if (!token) return false;
        op->watches.push_back(std::move(token));
        return true;
    };
    for (size_t i = 0; i < op->endpoint.count; ++i)
        if (!watch(op->endpoint.cancel[i], true)) return false;
    if (!watch(op->io.hEvent, false)) return false;
    op->arm();
    m_operation = std::move(op);
    return true;
}

bool pipe_reader::start(scl2::pipe::client& connection) { return begin(connection); }
bool pipe_reader::start(scl2::pipe::server_client& connection) { return begin(connection); }

void pipe_reader::stop()
{
    requireOwner();
    m_operation.reset();
}

void pipe_reader::finish(bool cancel)
{
    m_operation->settle(cancel);
    auto error = cancel ? ERROR_OPERATION_ABORTED : m_operation->error;
    m_operation.reset();
    if (error) failed.inline_emit(error);
    else readyRead.inline_emit();
}

} // namespace scl2::event
