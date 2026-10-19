#include "app.hpp"
#include "base.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>

#include <SharedCppLib2/platform.hpp>

namespace scl2::event {

struct application_impl {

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

    // Wakes the loop when a task is posted or an earlier deadline is inserted.
    std::condition_variable m_wake;

    static application_impl* p(void* pimpl) { return reinterpret_cast<application_impl*>(pimpl); }
};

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

    auto* impl = application_impl::p(m_impl);

    while (!exitFlag.load(std::memory_order_acquire)) {
        tick();

        // Sleep until a task is posted, exit is requested, or the next timer is
        // due. The predicate is what keeps a notification from being lost.
        std::unique_lock lock(impl->m_mutex);
        auto has_work = [this, impl] {
            return exitFlag.load(std::memory_order_acquire)
                || !impl->m_taskQueue.empty();
        };

        if (impl->m_timers.empty())
            impl->m_wake.wait(lock, has_work);
        else
            impl->m_wake.wait_until(lock, impl->m_timers.begin()->first, has_work);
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
    impl->m_wake.notify_one();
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
    impl->m_wake.notify_one();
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
    impl->m_wake.notify_one();
}

} // namespace scl2::event