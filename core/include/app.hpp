#pragma once

#include <vector>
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

// What the platform waits on: a HANDLE on Windows, a descriptor elsewhere.
#ifdef _WIN32
using native_handle = void*;
inline constexpr native_handle no_handle = nullptr;
#else
using native_handle = int;
inline constexpr native_handle no_handle = -1;
#endif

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

    static void dispatchEvent(event* e);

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

    static void registerDestroyLater(object* obj);
    static void unregisterDestroyLater(object* obj);

    static void registerRootObject(object* obj);
    static void unregisterRootObject(object* obj);

private:
    static std::atomic<application*> s_instance;
    std::thread::id owner_tid;
    std::atomic_bool exitFlag = false;
    std::atomic_int exitCode = 0;
    void* m_impl = nullptr;   // implementation pointer (pimpl idiom)
};


} // namespace event

// a little bit long
using application = event::application;
using app = event::application;

} // namespace scl2