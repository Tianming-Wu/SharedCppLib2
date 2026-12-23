#include "timer.hpp"
#include "context.hpp"

#include <ctime>

namespace scl2::event {

namespace {
    // Waking this often lets a changed system clock be noticed.
    constexpr std::chrono::seconds kRecheck{ 1 };

    void local_time(const std::time_t& t, std::tm& tm)
    {
#ifdef _WIN32
        localtime_s(&tm, &t);
#else
        localtime_r(&t, &tm);
#endif
    }
}

timer::timer(object *parent)
    : object(parent)
{
}

timer::timer(duration_t interval, object *parent)
    : object(parent), m_interval(interval)
{
}

timer::~timer() = default;   // dropping m_armed cancels the pending firing

std::chrono::system_clock::time_point timer::nextBoundary(
    std::chrono::system_clock::time_point from, timer_alignment align)
{
    if (align == timer_alignment::none) return from;

    // Second boundaries fall on the same instants in every time zone.
    if (align == timer_alignment::second)
        return std::chrono::floor<std::chrono::seconds>(from) + std::chrono::seconds(1);

    const std::time_t t =
        std::chrono::system_clock::to_time_t(std::chrono::floor<std::chrono::seconds>(from));

    std::tm tm{};
    local_time(t, tm);

    switch (align) {
    case timer_alignment::minute: tm.tm_sec = 0; tm.tm_min += 1; break;
    case timer_alignment::hour:   tm.tm_sec = 0; tm.tm_min = 0; tm.tm_hour += 1; break;
    case timer_alignment::day:    tm.tm_sec = 0; tm.tm_min = 0; tm.tm_hour = 0; tm.tm_mday += 1; break;
    default: break;
    }

    tm.tm_isdst = -1;   // let mktime decide, so a DST shift is handled

    const std::time_t next = std::mktime(&tm);
    if (next == static_cast<std::time_t>(-1)) return from + std::chrono::hours(24);

    return std::chrono::system_clock::from_time_t(next);
}

void timer::setAlignment(timer_alignment align)
{
    requireOwner();
    m_alignment = align;
    if (isActive()) start();   // re-align from now
}

void timer::start()
{
    requireOwner();
    m_armed.reset();

    if (m_alignment != timer_alignment::none)
        m_wallTarget = nextBoundary(std::chrono::system_clock::now(), m_alignment);
    else
        m_deadline = std::chrono::steady_clock::now() + m_interval;

    arm();
}

void timer::start(duration_t interval)
{
    requireOwner();
    m_interval = interval;
    start();
}

void timer::stop()
{
    requireOwner();
    m_armed.reset();
}

void timer::arm()
{
    auto token = std::make_shared<char>();
    m_armed = token;

    std::weak_ptr<void> guard = token;

    if (m_alignment != timer_alignment::none) {
        // Sleep towards the boundary, but never longer than kRecheck.
        auto wait = m_wallTarget - std::chrono::system_clock::now();
        if (wait < std::chrono::system_clock::duration::zero()) wait = {};
        if (wait > kRecheck) wait = kRecheck;

        m_deadline = std::chrono::steady_clock::now()
                   + std::chrono::duration_cast<std::chrono::steady_clock::duration>(wait);
    }

    if (!m_target->owner.load().lock()->postAt(m_deadline, [this, guard] { fire(guard); }, guard, m_target))
        m_armed.reset();
}

void timer::fire(const std::weak_ptr<void>& guard)
{
    if (guard.expired()) return;   // stopped, restarted or destroyed

    if (m_alignment != timer_alignment::none) {
        const auto now = std::chrono::system_clock::now();
        if (now < m_wallTarget) {   // the wall clock moved back, or this was a recheck
            arm();
            return;
        }

        // A later boundary has already passed, so this firing is stale: skip it
        // instead of delivering the missing ones back to back.
        if (nextBoundary(m_wallTarget, m_alignment) <= now) {
            m_wallTarget = nextBoundary(now, m_alignment);
            arm();
            return;
        }

        if (m_singleShot) {
            m_armed.reset();
        } else {
            m_wallTarget = nextBoundary(now, m_alignment);
            arm();
        }

        timeout.inline_emit();
        return;
    }

    // The next firing is scheduled first: a slot may stop or restart us.
    if (m_singleShot) {
        m_armed.reset();
    } else {
        m_deadline = m_fixedRate ? m_deadline + m_interval
                                 : std::chrono::steady_clock::now() + m_interval;
        arm();
    }

    timeout.inline_emit();
}

void timer::singleShot(duration_t interval, std::function<void()> fn)
{
    auto* loop = event_loop::current();
    auto due = std::chrono::steady_clock::now() + interval;
    if (loop) loop->postAt(due, std::move(fn));
    else application::postAt(due, std::move(fn));
}

} // namespace scl2::event