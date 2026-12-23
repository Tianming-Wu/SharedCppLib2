#pragma once

#include "event_loop.hpp"
#include <string>
#include <filesystem>
#include <thread>
#include <atomic>
#include <chrono>
#include <memory>
#include <functional>

namespace scl2 {

namespace event {

namespace fs = std::filesystem;

class object;
class event;

class application {
    friend class object;

public:
    application(int argc, char** argv);
    application(int argc, wchar_t** argv);
    application();

    ~application();

    application(const application&) = delete;
    application(application&&) = delete;

    int run();

    /// Synchronously deliver to one receiver on its owner thread.
    static bool sendEvent(object* receiver, event* e);
    /// Transfer ownership to one receiver's queue. True means accepted.
    static bool postEvent(object* receiver, std::unique_ptr<event> e);
    /// Synchronously visit all roots of the calling thread's loop.
    static void broadcastEvent(event* e);

    /// Runs `task` on the application thread during the next tick(). Thread-safe.
    static void post(std::function<void()> task);

    /// Runs `task` on the application thread at or after `due`; an expired `guard`
    /// drops it. Thread-safe.
    static void postAt(std::chrono::steady_clock::time_point due,
                       std::weak_ptr<void> guard,
                       std::function<void()> task);

    /// Runs `task` on the application thread at or after `due`. Thread-safe.
    static void postAt(std::chrono::steady_clock::time_point due, std::function<void()> task)
    {
        postAt(due, std::weak_ptr<void>{}, std::move(task));
    }

    /// Waits on `handle` while the loop is idle, and runs `onReady` on the
    /// application thread once it signals. At most 63 handles at a time.
    /// @return a token; the registration ends when it is released. Thread-safe.
    static std::shared_ptr<void> watch(native_handle handle, std::function<void()> onReady);

    // static tool functions that does not involve the application instance

    static fs::path applicationPath();
    static fs::path applicationDir();

    static void exit(int exitcode = 0);
    static void setReturnCode(int returnCode);

    static void terminate();

protected:
    static application* instance();

    void tick();
    void waitForWork();

private:
    static std::atomic<application*> s_instance;
    event_loop m_loop;
};


} // namespace event

// a little bit long
using application = event::application;
using app = event::application;

} // namespace scl2