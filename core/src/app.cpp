#include "app.hpp"
#include "base.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#else
    #include <fcntl.h>
    #include <poll.h>
    #include <unistd.h>
#endif

#include <SharedCppLib2/platform.hpp>

namespace scl2::event {

struct application_impl {

    application_impl();
    ~application_impl();

    application_impl(const application_impl&) = delete;
    application_impl& operator=(const application_impl&) = delete;

    // Guards what any thread may touch; m_processingObjects is loop-thread only.
    std::mutex m_mutex;

    std::vector<object*> m_rootObjects;

    std::vector<object*> m_destroyLaterObjects;
    std::vector<object*> m_processingObjects;

    // Callables posted from any thread, run by the loop thread in tick().
    std::deque<std::function<void()>> m_taskQueue;

    // Callables due at a steady-clock deadline; `guarded` entries are dropped
    // once their guard has expired.
    struct timer_entry {
        std::function<void()> fire;
        std::weak_ptr<void> guard;
        bool guarded = false;
    };
    std::multimap<std::chrono::steady_clock::time_point, timer_entry> m_timers;

    // Wakes the loop: a task was posted, exit was requested, or a handle was
    // added to m_waits. Safe from any thread.
    void wake();

    // Handles the loop waits on besides its own wakeup.
    struct wait_source {
        native_handle handle = no_handle;
        std::function<void()> onReady;
        std::weak_ptr<void> guard;
        bool guarded = false;
    };
    std::vector<wait_source> m_waits;
    bool m_waitsDirty = false;

    // The object a wake() signals; the platform's own wait needs one.
    native_handle m_wakeHandle = no_handle;
#ifndef _WIN32
    int m_wakeWrite = -1;   // the writing end of the self-pipe
#endif

    static application_impl* p(void* pimpl) { return reinterpret_cast<application_impl*>(pimpl); }
};

namespace {
    // WaitForMultipleObjects takes 64 handles at most, and one of them is the wakeup.
    constexpr size_t kMaxWaitSources = 63;
}

application_impl::application_impl()
{
#ifdef _WIN32
    m_wakeHandle = CreateEventW(nullptr, FALSE, FALSE, nullptr);
#else
    int fds[2] = { -1, -1 };
    if (::pipe(fds) == 0) {
        ::fcntl(fds[0], F_SETFL, O_NONBLOCK);
        ::fcntl(fds[1], F_SETFL, O_NONBLOCK);
        m_wakeHandle = fds[0];
        m_wakeWrite = fds[1];
    }
#endif
}

application_impl::~application_impl()
{
#ifdef _WIN32
    if (m_wakeHandle) CloseHandle(static_cast<HANDLE>(m_wakeHandle));
#else
    if (m_wakeHandle >= 0) ::close(m_wakeHandle);
    if (m_wakeWrite >= 0) ::close(m_wakeWrite);
#endif
}

void application_impl::wake()
{
#ifdef _WIN32
    if (m_wakeHandle) SetEvent(static_cast<HANDLE>(m_wakeHandle));
#else
    if (m_wakeWrite >= 0) {
        const char byte = 1;
        [[maybe_unused]] const auto written = ::write(m_wakeWrite, &byte, 1);
    }
#endif
}

#define s_appimpl(INSTANCE) reinterpret_cast<application_impl*>(INSTANCE->m_impl)
#define appimpl() s_appimpl(application::instance())

std::atomic<application*> application::s_instance{ nullptr };

application::application([[maybe_unused]] int argc, [[maybe_unused]] char **argv)
{
    if (s_instance.load()) {
        throw std::runtime_error("Only one instance of application is allowed.");
    }
    s_instance.store(this);
    m_impl = new application_impl();
    owner_tid = std::this_thread::get_id();
}

application::application([[maybe_unused]] int argc, [[maybe_unused]] wchar_t **argv)
{
    if (s_instance.load()) {
        throw std::runtime_error("Only one instance of application is allowed.");
    }
    s_instance.store(this);
    m_impl = new application_impl();
    owner_tid = std::this_thread::get_id();
}

application::application()
{
    if (s_instance.load()) {
        throw std::runtime_error("Only one instance of application is allowed.");
    }
    s_instance.store(this);
    m_impl = new application_impl();
    owner_tid = std::this_thread::get_id();
}

application::~application()
{
    // A destructor cannot throw, so this is an assertion.
    assert(owner_tid == std::this_thread::get_id());

    delete application_impl::p(m_impl);
    m_impl = nullptr;
    s_instance.store(nullptr);
}

int application::run()
{
    if (owner_tid != std::this_thread::get_id())
        throw std::runtime_error("Application cannot run in different thread than the thread that owns it.");

    while (!exitFlag.load(std::memory_order_acquire)) {
        tick();
        waitForWork();
    }

    return exitCode.load(std::memory_order_relaxed);
}

void application::dispatchEvent(event *e)
{
    auto* impl = appimpl();

    // Copy the root list: handlers may create or destroy objects.
    std::vector<object*> roots;
    {
        std::lock_guard<std::mutex> lock(impl->m_mutex);
        roots = impl->m_rootObjects;
    }

    for (object* root : roots) {
        // A handler may have destroyed it.
        {
            std::lock_guard<std::mutex> lock(impl->m_mutex);
            if (std::find(impl->m_rootObjects.begin(), impl->m_rootObjects.end(), root) == impl->m_rootObjects.end())
                continue;
        }
        root->onDispatch(e);
    }
}

void application::post(std::function<void()> task)
{
    auto* app = s_instance.load(std::memory_order_acquire);
    if (!app) return;

    auto* impl = s_appimpl(app);
    std::lock_guard<std::mutex> lock(impl->m_mutex);
    impl->m_taskQueue.push_back(std::move(task));
    impl->wake();
}

fs::path application::applicationPath() { return platform::executable_path(); }
fs::path application::applicationDir() { return platform::executable_dir(); }

void application::exit(int exitcode)
{
    // Safe from any thread; the flag is set under the lock so a running loop
    // cannot miss it.
    auto* app = s_instance.load(std::memory_order_acquire);
    if (!app) return;

    auto* impl = s_appimpl(app);
    {
        // Under the lock, so the loop cannot check the flag, find it clear and
        // then miss the notification.
        std::lock_guard<std::mutex> lock(impl->m_mutex);
        app->exitCode.store(exitcode, std::memory_order_relaxed);
        app->exitFlag.store(true, std::memory_order_release);
    }
    impl->wake();
}

void application::setReturnCode(int returnCode)
{
    auto* app = s_instance.load(std::memory_order_acquire);
    if (!app) return;

    app->exitCode.store(returnCode, std::memory_order_relaxed);
}

void application::terminate()
{
    std::terminate();
}

// I'd rather prefer an exception to an access violation, the latter one just feels unprofessional.
application *application::instance()
{
    auto* app = s_instance.load(std::memory_order_acquire);
    if (!app) {
        throw std::runtime_error("No instance of application is available.");
    }
    return app;
}

void application::tick()
{
    auto* impl = application_impl::p(m_impl);

    // Run everything posted from any thread (signal deliveries, user tasks).
    // Swapping the queue defers what they post to the next tick.
    std::deque<std::function<void()>> tasks;
    {
        std::lock_guard<std::mutex> lock(impl->m_mutex);
        tasks.swap(impl->m_taskQueue);
    }
    while (!tasks.empty()) {
        std::function<void()> task = std::move(tasks.front());
        tasks.pop_front();
        task();
    }

    // Due timers are collected under the lock and fired without it.
    std::vector<std::function<void()>> due;
    {
        std::lock_guard<std::mutex> lock(impl->m_mutex);
        const auto now = std::chrono::steady_clock::now();
        auto it = impl->m_timers.begin();
        while (it != impl->m_timers.end() && it->first <= now) {
            if (!it->second.guarded || !it->second.guard.expired())
                due.push_back(std::move(it->second.fire));
            it = impl->m_timers.erase(it);
        }
    }
    for (auto& fire : due) fire();

    // Deleting runs destructors, which re-enter the application: only the swap
    // is done under the lock.
    {
        std::lock_guard<std::mutex> lock(impl->m_mutex);
        impl->m_processingObjects.swap(impl->m_destroyLaterObjects);
    }

    while (!impl->m_processingObjects.empty()) {
        object* obj = impl->m_processingObjects.front();
        impl->m_processingObjects.erase(impl->m_processingObjects.begin());
        delete obj;
    }
}

void application::registerDestroyLater(object *obj)
{
    if (!obj) return;
    auto* impl = appimpl();

    std::lock_guard<std::mutex> lock(impl->m_mutex);
    impl->m_destroyLaterObjects.push_back(obj);
}

void application::unregisterDestroyLater(object *obj)
{
    auto* app = s_instance.load(std::memory_order_acquire);
    if (!app || !obj) return;

    auto* impl = s_appimpl(app);
    {
        std::lock_guard<std::mutex> lock(impl->m_mutex);
        impl->m_destroyLaterObjects.erase(
            std::remove(impl->m_destroyLaterObjects.begin(), impl->m_destroyLaterObjects.end(), obj),
            impl->m_destroyLaterObjects.end());
    }

    // m_processingObjects belongs to the loop thread only.
    impl->m_processingObjects.erase(
        std::remove(impl->m_processingObjects.begin(), impl->m_processingObjects.end(), obj),
        impl->m_processingObjects.end());
}

void application::registerRootObject(object *obj)
{
    if (!obj) return;
    auto* impl = appimpl();

    std::lock_guard<std::mutex> lock(impl->m_mutex);
    impl->m_rootObjects.push_back(obj);
}

void application::unregisterRootObject(object *obj)
{
    auto* app = s_instance.load(std::memory_order_acquire);
    if (!app || !obj) return;

    auto* impl = s_appimpl(app);
    std::lock_guard<std::mutex> lock(impl->m_mutex);
    impl->m_rootObjects.erase(
        std::remove(impl->m_rootObjects.begin(), impl->m_rootObjects.end(), obj),
        impl->m_rootObjects.end());
}

namespace {
    // An empty weak_ptr also answers expired(), so ask emptiness separately.
    bool is_empty(const std::weak_ptr<void>& p)
    {
        return !p.owner_before(std::weak_ptr<void>{}) && !std::weak_ptr<void>{}.owner_before(p);
    }
}

void application::postAt(std::chrono::steady_clock::time_point due,
                         std::weak_ptr<void> guard,
                         std::function<void()> task)
{
    auto* app = s_instance.load(std::memory_order_acquire);
    if (!app) return;

    const bool guarded = !is_empty(guard);

    auto* impl = s_appimpl(app);
    {
        std::lock_guard<std::mutex> lock(impl->m_mutex);
        impl->m_timers.emplace(due, application_impl::timer_entry{
            std::move(task), std::move(guard), guarded });
    }

    // The loop may be waiting for a later deadline.
    impl->wake();
}

std::shared_ptr<void> application::watch(native_handle handle, std::function<void()> onReady)
{
    auto* app = s_instance.load(std::memory_order_acquire);
    if (!app || handle == no_handle || !onReady) return nullptr;

    auto token = std::make_shared<char>();
    auto* impl = s_appimpl(app);
    {
        std::lock_guard<std::mutex> lock(impl->m_mutex);
        if (impl->m_waits.size() >= kMaxWaitSources) return nullptr;

        impl->m_waits.push_back(application_impl::wait_source{
            handle, std::move(onReady), std::weak_ptr<void>(token), true });
        impl->m_waitsDirty = true;
    }

    impl->wake();   // the loop has to pick the new handle up
    return token;
}

void application::waitForWork()
{
    auto* impl = application_impl::p(m_impl);

    std::vector<application_impl::wait_source> sources;
    long long timeout_ms = -1;   // -1: wait for something to happen

    {
        std::lock_guard<std::mutex> lock(impl->m_mutex);
        if (!impl->m_taskQueue.empty() || exitFlag.load(std::memory_order_acquire)) return;

        if (impl->m_waitsDirty) {
            std::erase_if(impl->m_waits, [](const application_impl::wait_source& s) {
                return s.guarded && s.guard.expired();
            });
            impl->m_waitsDirty = false;
        }

        sources = impl->m_waits;

        // A timer deadline bounds the wait.
        if (!impl->m_timers.empty()) {
            const auto now = std::chrono::steady_clock::now();
            const auto due = impl->m_timers.begin()->first;
            timeout_ms = due <= now
                ? 0
                : std::chrono::ceil<std::chrono::milliseconds>(due - now).count();
        }
    }

    size_t ready = sources.size();   // == size: nothing but the wakeup signalled

#ifdef _WIN32
    std::vector<HANDLE> handles;
    handles.reserve(1 + sources.size());
    handles.push_back(static_cast<HANDLE>(impl->m_wakeHandle));
    for (const auto& s : sources) handles.push_back(static_cast<HANDLE>(s.handle));

    const DWORD result = WaitForMultipleObjects(
        static_cast<DWORD>(handles.size()), handles.data(), FALSE,
        timeout_ms < 0 ? INFINITE : static_cast<DWORD>(timeout_ms));

    if (result > WAIT_OBJECT_0 && result < WAIT_OBJECT_0 + handles.size())
        ready = result - WAIT_OBJECT_0 - 1;
#else
    std::vector<struct pollfd> fds;
    fds.reserve(1 + sources.size());
    fds.push_back({ impl->m_wakeHandle, POLLIN, 0 });
    for (const auto& s : sources) fds.push_back({ s.handle, POLLIN, 0 });

    if (::poll(fds.data(), fds.size(), static_cast<int>(timeout_ms)) > 0) {
        if (fds[0].revents) {
            char drain[64];
            while (::read(impl->m_wakeHandle, drain, sizeof drain) > 0) {}
        } else {
            for (size_t i = 1; i < fds.size(); ++i)
                if (fds[i].revents) { ready = i - 1; break; }
        }
    }
#endif

    if (ready >= sources.size()) return;   // a wakeup, a timeout, or a handle that is gone

    const auto& source = sources[ready];
    if (source.guarded && source.guard.expired()) return;

    std::lock_guard<std::mutex> lock(impl->m_mutex);
    impl->m_taskQueue.push_back(source.onReady);
}

} // namespace scl2::event