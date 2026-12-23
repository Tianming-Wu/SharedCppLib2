#pragma once

#include "base.hpp"

#include <chrono>

namespace scl2::event {


/// The wall-clock boundaries a timer can fire on.
enum class timer_alignment {
    none,
    second,   ///< every second
    minute,   ///< every minute, at :00.000
    hour,     ///< every hour, at :00:00.000
    day,      ///< every day, at local midnight
};

/// A repeating or one-shot timer.
///
/// Firing happens during tick(), on the owning thread, and `timeout` is
/// emitted inline for local slots. Remote receivers are queued.
class timer : public object {
public:
    using duration_t = std::chrono::milliseconds;
    using time_point_t = std::chrono::steady_clock::time_point;

    explicit timer(object* parent = nullptr);
    explicit timer(duration_t interval, object* parent = nullptr);
    ~timer() override;

    std::string_view friendlyName() const override { return "timer"; }
    std::string_view objectName() const override { return "timer"; }

    void setInterval(duration_t interval) { requireOwner(); m_interval = interval; }
    duration_t interval() const { return m_interval; }

    /// Fires once and stays inactive afterwards.
    void setSingleShot(bool once) { requireOwner(); m_singleShot = once; }
    bool isSingleShot() const { return m_singleShot; }

    /// Fixed rate (the default) gives the n-th firing a due time of start() plus
    /// n intervals, so the schedule does not drift and missed firings arrive back
    /// to back. Disabled, every interval is measured from the previous firing.
    void setFixedRate(bool fixedRate) { requireOwner(); m_fixedRate = fixedRate; }
    bool isFixedRate() const { return m_fixedRate; }

    /// Fires on every boundary of `align` instead of every interval, never before
    /// the boundary and never for a boundary missed while the loop was busy.
    /// The wall clock is re-checked at least once a second, so a changed system
    /// time re-aligns the timer. Setting this on a running timer restarts it.
    void setAlignment(timer_alignment align);
    timer_alignment alignment() const { return m_alignment; }

    /// @return the first boundary of `align` strictly after `from`, local time.
    static std::chrono::system_clock::time_point nextBoundary(
        std::chrono::system_clock::time_point from, timer_alignment align);

    /// Starts the timer; calling this while active restarts it.
    void start();
    void start(duration_t interval);
    void stop();

    bool isActive() const { return static_cast<bool>(m_armed); }

    /// @return when the next firing is currently expected; for an aligned timer
    /// this is the current sleep target, at most a second ahead.
    time_point_t deadline() const { return m_deadline; }

    /// Fires once after `interval` on the receiver thread.
    template<typename Receiver, typename... SlotArgs>
        requires std::derived_from<Receiver, object>
    static void singleShot(duration_t interval, Receiver* receiver, void (Receiver::*slot)(SlotArgs...))
    {
        static_assert(sizeof...(SlotArgs) == 0);
        singleShot(interval, [dest = receiver->weakInvoker(), receiver, slot] {
            auto call = [receiver, slot] { std::invoke(slot, receiver); };
            if (dest.isCurrentThread()) call();
            else dest.post(call);
        });
    }

    /// Fires the callable once; no object is created.
    static void singleShot(duration_t interval, std::function<void()> fn);

public:
    signal<> timeout;

private:
    void arm();
    void fire(const std::weak_ptr<void>& guard);

    duration_t m_interval{0};
    time_point_t m_deadline{};
    std::chrono::system_clock::time_point m_wallTarget{};

    bool m_singleShot = false;
    bool m_fixedRate = true;
    bool canMove() const override { return !isActive(); }
    timer_alignment m_alignment = timer_alignment::none;

    /// Non-null while armed; the queued firing holds only a weak reference.
    std::shared_ptr<void> m_armed;

};

} // namespace scl2::event