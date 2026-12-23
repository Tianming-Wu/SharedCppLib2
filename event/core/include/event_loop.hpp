#pragma once

#include <chrono>
#include <functional>
#include <memory>

namespace scl2::event {

class object;
class thread;
class event;
namespace detail { struct context; struct target; }

// What the platform waits on: a HANDLE on Windows, a descriptor elsewhere.
#ifdef _WIN32
using native_handle = void*;
inline constexpr native_handle no_handle = nullptr;
#else
using native_handle = int;
inline constexpr native_handle no_handle = -1;
#endif

// One loop per OS thread. Construct before creating objects on that thread.
class event_loop {
    friend class application;
    friend class thread;
    friend class object;
    friend class weak_invoker;
    std::shared_ptr<detail::context> m_context;
    explicit event_loop(std::shared_ptr<detail::context> context);

public:
    event_loop();
    ~event_loop();
    event_loop(const event_loop&) = delete;
    event_loop& operator=(const event_loop&) = delete;

    static event_loop* current() noexcept;
    int exec();
    void quit(int code = 0);
    bool post(std::function<void()> task);
    bool postAt(std::chrono::steady_clock::time_point due,
                std::function<void()> task, std::weak_ptr<void> guard = {});
    std::shared_ptr<void> watch(native_handle handle, std::function<void()> ready);
    void broadcastEvent(event* e);
};

} // namespace scl2::event
