#include "timer.hpp"

namespace scl2::event {

timer::timer(object *parent)
    : object(parent)
{
}

timer::timer(duration_t interval, object *parent)
    : object(parent), m_interval(interval)
{
}

timer::~timer() = default;   // dropping m_armed cancels the pending firing

void timer::start()
{
    m_armed.reset();
    m_deadline = std::chrono::steady_clock::now() + m_interval;
    arm();
}

void timer::start(duration_t interval)
{
    m_interval = interval;
    start();
}

void timer::stop()
{
    m_armed.reset();
}

void timer::arm()
{
    auto token = std::make_shared<char>();
    m_armed = token;

    std::weak_ptr<void> guard = token;
    application::postAt(m_deadline, guard, [this, guard] {
        if (guard.expired()) return;   // stopped, restarted or destroyed

        // The next firing is scheduled first: a slot may stop or restart us.
        if (m_singleShot) {
            m_armed.reset();
        } else {
            m_deadline = m_fixedRate ? m_deadline + m_interval
                                     : std::chrono::steady_clock::now() + m_interval;
            arm();
        }

        timeout.inline_emit();

        if (m_deleteWhenFired) destroyLater();
    });
}

void timer::singleShot(duration_t interval, std::function<void()> fn)
{
    application::postAt(std::chrono::steady_clock::now() + interval, std::move(fn));
}

} // namespace scl2::event