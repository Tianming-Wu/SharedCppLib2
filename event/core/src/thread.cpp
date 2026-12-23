#include "thread.hpp"
#include "context.hpp"

#include <stdexcept>

namespace scl2::event {

thread::thread(object* parent)
    : object(parent), m_context(std::make_shared<detail::context>()) {}

thread::~thread()
{
    if (running()) std::terminate();
}

void thread::run() { exec(); }

int thread::exec()
{
    if (!isCurrentThread()) throw std::logic_error("Wrong worker thread");
    return event_loop::current()->exec();
}

bool thread::post(std::function<void()> task)
{
    return m_context.load()->post(std::move(task));
}

void thread::quit(int code) { m_context.load()->quit(code); }

bool thread::onFinishing(std::function<void()> task)
{
    if (!task) return false;
    auto ctx = m_context.load();
    std::lock_guard lock(ctx->mutex);
    if (ctx->stopping) return false;
    ctx->finalizers.push_back(std::move(task));
    return true;
}

void thread::start()
{
    if (m_thread.joinable() || running())
        throw std::logic_error("Previous thread still running or joinable");

    auto ctx = m_context.load();
    if (ctx->completed) {
        ctx = std::make_shared<detail::context>();
        m_context.store(ctx);
    }
    m_stopRequested = false;
    m_running = true;
    try {
        m_thread = std::thread([this, ctx] {
            m_tid = std::this_thread::get_id();
            {
                event_loop loop(ctx);
                started.emit();
                run();
                loop.quit();
                for (auto& fn : ctx->finalizers) fn();
                ctx->finalizers.clear();
            }
            ctx->completed = true;
            finished.emit();
            m_tid = std::thread::id{};
            std::lock_guard lock(m_mutex);
            m_running = false;
            m_stopped.notify_all();
        });
    } catch (...) {
        std::lock_guard lock(m_mutex);
        m_running = false;
        m_stopped.notify_all();
        throw;
    }
}

void thread::join()
{
    if (m_thread.joinable()) m_thread.join();
}

void thread::detach()
{
    if (m_thread.joinable()) m_thread.detach();
}

bool thread::waitForFinished(std::chrono::milliseconds timeout)
{
    if (isCurrentThread()) return false;

    std::unique_lock<std::mutex> lock(m_mutex);
    return m_stopped.wait_for(lock, timeout, [this] {
        return !m_running.load(std::memory_order::acquire);
    });
}

void thread::waitForFinished()
{
    if (isCurrentThread()) return;

    std::unique_lock<std::mutex> lock(m_mutex);
    m_stopped.wait(lock, [this] {
        return !m_running.load(std::memory_order::acquire);
    });
}


}