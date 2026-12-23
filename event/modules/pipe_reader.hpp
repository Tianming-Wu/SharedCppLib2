#pragma once

#include "base.hpp"

namespace scl2::pipe { class client; class server_client; }

namespace scl2::event {

/// One-shot read notification. Keep the connection open and exclusively
/// borrowed until completion or stop(). cancel() remains safe from another thread.
class pipe_reader : public object {
public:
    explicit pipe_reader(object* parent = nullptr);
    ~pipe_reader() override;

    bool start(scl2::pipe::client& connection);
    bool start(scl2::pipe::server_client& connection);
    void stop();
    bool active() const { return !!m_operation; }

    signal<> readyRead;
    signal<unsigned long> failed; // Win32 error, including ERROR_OPERATION_ABORTED

private:
    struct operation;
    std::unique_ptr<operation> m_operation;
    bool canMove() const override { return !active(); }
    template<class Connection> bool begin(Connection& connection);
    void finish(bool cancel);
};

} // namespace scl2::event
