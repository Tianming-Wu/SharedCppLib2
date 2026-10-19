#include "thread.hpp"

#include <stdexcept>

namespace scl2::event {

thread::~thread()
{
    // ~std::thread() terminates if the thread is still joinable, as intended.
}

void thread::start()
{
    if (m_thread.joinable())
        throw std::logic_error("thread::start(): join() or detach() the previous run first");

    m_stopRequested.store(false, std::memory_order::release);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_running.store(true, std::memory_order::release);
    }

    m_thread = std::thread([this] {
        m_tid.store(std::this_thread::get_id(), std::memory_order::release);
        run();
        m_tid.store(std::thread::id{}, std::memory_order::release);

        // Emitted before m_running clears, so waitForFinished() means the body
        // is done with the object.
        finished.emit();
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_running.store(false, std::memory_order::release);
        }
        m_stopped.notify_all();
    });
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