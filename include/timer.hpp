#pragma once

#include "base.hpp"

#include <chrono>

namespace scl2::event {


/// A repeating or one-shot timer.
///
/// Firing happens during tick(), on the application thread, and `timeout` is
/// emitted inline, so its slots run in that same tick.
class timer : public object {
public:
    using duration_t = std::chrono::milliseconds;
    using time_point_t = std::chrono::steady_clock::time_point;

    explicit timer(object* parent = nullptr);
    explicit timer(duration_t interval, object* parent = nullptr);
    ~timer() override;

    std::string_view friendlyName() const override { return "timer"; }
    std::string_view objectName() const override { return "timer"; }

    void setInterval(duration_t interval) { m_interval = interval; }
    duration_t interval() const { return m_interval; }

    /// Fires once and stays inactive afterwards.
    void setSingleShot(bool once) { m_singleShot = once; }
    bool isSingleShot() const { return m_singleShot; }

    /// Fixed rate (the default) gives the n-th firing a due time of start() plus
    /// n intervals, so the schedule does not drift and missed firings arrive back
    /// to back. Disabled, every interval is measured from the previous firing.
    void setFixedRate(bool fixedRate) { m_fixedRate = fixedRate; }
    bool isFixedRate() const { return m_fixedRate; }

    /// Starts the timer; calling this while active restarts it.
    void start();
    void start(duration_t interval);
    void stop();

    bool isActive() const { return static_cast<bool>(m_armed); }

    /// @return the due time of the next firing.
    time_point_t deadline() const { return m_deadline; }

    /// Fires once after `interval` and deletes the timer.
    template<typename Receiver, typename... SlotArgs>
        requires std::derived_from<Receiver, object>
    static void singleShot(duration_t interval, Receiver* receiver, void (Receiver::*slot)(SlotArgs...))
    {
        auto* tm = new timer(interval);
        tm->m_singleShot = true;
        tm->m_deleteWhenFired = true;
        connect(tm, &timer::timeout, receiver, slot);
        tm->start();
    }

    /// Fires the callable once; no object is created.
    static void singleShot(duration_t interval, std::function<void()> fn);

public:
    signal<> timeout;

private:
    void arm();

    duration_t m_interval{0};
    time_point_t m_deadline{};

    bool m_singleShot = false;
    bool m_fixedRate = true;
    bool m_deleteWhenFired = false;

    /// Non-null while armed; the queued firing holds only a weak reference.
    std::shared_ptr<void> m_armed;

};

} // namespace scl2::event