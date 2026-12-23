#pragma once

#include "base.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace scl2::event {

/// A thread that runs run() once started.
///
/// Destroying a thread that is still joinable terminates the program, as
/// std::thread does: call join() or detach() first.
class thread : public object {
    friend class object;
public:
    explicit thread(object* parent = nullptr);

    /// Destroys the object; a still joinable thread terminates the program.
    ~thread() override;

    /// The body of the thread. Must return before the object is destroyed.
    virtual void run();

    /// Target the managed thread. invoke() on this object targets its creator.
    bool post(std::function<void()> task);
    void quit(int code = 0);
    /// Runs on the worker after run() returns, before deferred destruction.
    bool onFinishing(std::function<void()> task);

    std::string_view friendlyName() const override { return "thread"; }
    std::string_view objectName() const override { return "thread"; }

    /// Starts run() on a new thread.
    /// @throws std::logic_error if the previous run was neither joined nor detached.
    void start();

    bool joinable() const { return m_thread.joinable(); }
    void join();
    void detach();

    /// @return true while run() has not returned yet.
    bool active() const { return m_running.load(std::memory_order::acquire); }
    bool running() const { return m_running.load(std::memory_order::acquire); }

    /// Waits until run() returns.
    /// @return false if the timeout elapsed first, or when called from this thread.
    bool waitForFinished(std::chrono::milliseconds timeout);

    /// Waits until run() returns.
    void waitForFinished();

    /// A hint for run(), which has to check it and return.
    void requestStop() { m_stopRequested.store(true, std::memory_order::release); }
    bool stopRequested() const { return m_stopRequested.load(std::memory_order::acquire); }

    bool isCurrentThread() const
    {
        return std::this_thread::get_id() == m_tid.load(std::memory_order::acquire);
    }
    std::thread::id threadId() const { return m_tid.load(std::memory_order::acquire); }

protected:
    int exec();

public:
    signal<> started;
    signal<> finished;

private:
    std::atomic<std::shared_ptr<detail::context>> m_context;
    std::atomic<std::thread::id> m_tid{};
    std::thread m_thread;
    std::atomic_bool m_running = false;
    std::atomic_bool m_stopRequested = false;

    std::mutex m_mutex;
    std::condition_variable m_stopped;

};


} // namespace scl2::event