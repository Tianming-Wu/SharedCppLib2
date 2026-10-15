#include "app.hpp"
#include "base.hpp"

#include <algorithm>
#include <cassert>
#include <deque>
#include <functional>
#include <mutex>
#include <stdexcept>

#include <SharedCppLib2/platform.hpp>

namespace scl2::event {

struct application_impl {

    // Guards m_rootObjects, m_destroyLaterObjects and m_taskQueue, which may be
    // touched from any thread. m_processingObjects is only ever touched by the
    // loop thread and is intentionally not covered.
    std::mutex m_mutex;

    std::vector<object*> m_rootObjects;

    std::vector<object*> m_destroyLaterObjects;
    std::vector<object*> m_processingObjects;

    // Callables posted from any thread, run by the loop thread in tick().
    std::deque<std::function<void()>> m_taskQueue;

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
    // The application must be destroyed on the thread that owns it; anything
    // else would race with a running loop. A destructor cannot report that, so
    // this is a debug assertion rather than an exception.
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
    }

    return exitCode.load(std::memory_order_relaxed);
}

void application::dispatchEvent(event *e)
{
    auto* impl = appimpl();

    // Copy the root list under the lock: handing the event to a handler may
    // create or destroy objects and thus mutate the list while we iterate.
    std::vector<object*> roots;
    {
        std::lock_guard<std::mutex> lock(impl->m_mutex);
        roots = impl->m_rootObjects;
    }

    for (object* root : roots) {
        // A handler may have destroyed another root in the meantime; skip it.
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
}

fs::path application::applicationPath() { return platform::executable_path(); }
fs::path application::applicationDir() { return platform::executable_dir(); }

void application::exit(int exitcode)
{
    // Safe to call from any thread. Reads the instance atomically instead of
    // going through instance(), which throws when the application is gone.
    auto* app = s_instance.load(std::memory_order_acquire);
    if (!app) return;

    app->exitCode.store(exitcode, std::memory_order_relaxed);
    app->exitFlag.store(true, std::memory_order_release);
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
    // Swap the queue out first so tasks posted while running are deferred to
    // the next tick, and so a task may re-enter post() without deadlocking.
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

    // Swap the queue aside before deleting anything. Only the swap is locked;
    // deleting an object runs destructors, which may re-enter the application
    // (unregisterDestroyLater) and would deadlock on a non-recursive mutex.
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

    // m_processingObjects belongs to the loop thread only: it is filled by
    // tick() and emptied by the destructors tick() itself runs.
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

} // namespace scl2::event