#include "context.hpp"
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

namespace scl2::event {

namespace {
    thread_local event_loop* localLoop = nullptr;
}

event_loop::event_loop() : event_loop(std::make_shared<detail::context>()) {}

event_loop::event_loop(std::shared_ptr<detail::context> ctx) : m_context(std::move(ctx))
{
    if (localLoop) throw std::logic_error("Thread already has an event loop");
    localLoop = this;
}

event_loop::~event_loop()
{
    assert(current() == this);
    quit();
    // Drop canceled captures on the owner thread, outside queue locks.
    decltype(m_context->m_waits) waits;
    {
        std::lock_guard lock(m_context->mutex);
        waits.swap(m_context->m_waits);
    }
    waits.clear();
    m_context->tasks.clear();
    m_context->processing.clear();
    m_context->m_timers.clear();
    m_context->destroyPending();
    localLoop = nullptr;
}

event_loop* event_loop::current() noexcept { return localLoop; }

int event_loop::exec()
{
    auto& ctx = *m_context;
    if (current() != this || ctx.executing)
        throw std::logic_error("Event loop already running or on wrong thread");

    ctx.executing = true;
    struct reset { bool& flag; ~reset() { flag = false; } } guard{ctx.executing};
    for (;;) {
        ctx.tick();
        {
            std::lock_guard lock(ctx.mutex);
            if (ctx.stopping && ctx.tasks.empty() && !ctx.incoming) break;
        }
        ctx.waitForWork();
    }
    return ctx.code.load();
}

void event_loop::quit(int code) { m_context->quit(code); }

bool event_loop::post(std::function<void()> task)
{
    return m_context->post(std::move(task));
}

bool event_loop::postAt(std::chrono::steady_clock::time_point due,
                        std::function<void()> task, std::weak_ptr<void> guard)
{
    return m_context->postAt(due, std::move(task), std::move(guard));
}

std::shared_ptr<void> event_loop::watch(native_handle handle, std::function<void()> ready)
{
    return m_context->watch(handle, std::move(ready));
}

void event_loop::dispatchEvent(event* e)
{
    if (current() != this) throw std::logic_error("Wrong event thread");
    std::vector<std::shared_ptr<detail::target>> roots;
    {
        std::lock_guard lock(m_context->mutex);
        for (auto& root : m_context->roots)
            if (!root->transit) roots.push_back(root);
    }
    for (auto& root : roots)
        if (root->owner.load().lock() == m_context && root->alive && !root->instance->parent())
            root->instance->onDispatch(e);
}

namespace {
    // WaitForMultipleObjects takes 64 handles at most, and one of them is the wakeup.
    constexpr size_t kMaxWaitSources = 63;
}

detail::context::context()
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
    if (m_wakeHandle == no_handle) throw std::runtime_error("Cannot create wake handle");
}

detail::context::~context()
{
#ifdef _WIN32
    if (m_wakeHandle) CloseHandle(static_cast<HANDLE>(m_wakeHandle));
#else
    if (m_wakeHandle >= 0) ::close(m_wakeHandle);
    if (m_wakeWrite >= 0) ::close(m_wakeWrite);
#endif
}

void detail::context::wake()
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


void detail::context::quit(int value)
{
    {
        std::lock_guard lock(mutex);
        stopping = true;
        code = value;
    }
    wake();
}

bool detail::context::post(std::function<void()> task)
{
    if (!task) return false;
    {
        std::lock_guard lock(mutex);
        if (stopping) return false;
        tasks.push_back({{}, std::move(task)});
    }
    wake();
    return true;
}

void detail::context::dispatch(std::function<void()>& fn)
{
    inCallback = true;
    struct finish {
        context& ctx;
        ~finish() {
            ctx.inCallback = false;
            for (auto& publish : ctx.handoffs) publish();
            ctx.handoffs.clear();
        }
    } guard{*this};
    fn();
}

void detail::context::tick()
{
    {
        std::lock_guard lock(mutex);
        processing.splice(processing.end(), tasks);
    }
    // Migration can splice the remainder of this batch onto another loop.
    while (!processing.empty()) {
        auto item = std::move(processing.front());
        processing.pop_front();
        if (!item.receiver || item.receiver->alive) dispatch(item.call);
    }

    decltype(m_timers) due;
    {
        std::lock_guard lock(mutex);
        const auto now = std::chrono::steady_clock::now();
        while (!stopping && !m_timers.empty() && m_timers.begin()->first <= now)
            due.insert(m_timers.extract(m_timers.begin()));
    }
    for (auto& [_, entry] : due)
        if (!entry.guarded || !entry.guard.expired()) dispatch(entry.fire);

    destroyPending();
}

void detail::context::destroyPending()
{
    while (!deferred.empty()) {
        auto batch = std::move(deferred);
        deferred.clear();
        for (auto& target : batch)
            if (target->alive) delete target->instance;
    }
}

bool detail::context::postAt(std::chrono::steady_clock::time_point due,
                             std::function<void()> task, std::weak_ptr<void> guard)
{
    if (!task) return false;
    const std::weak_ptr<void> empty;
    const bool guarded = guard.owner_before(empty) || empty.owner_before(guard);
    {
        std::lock_guard lock(mutex);
        if (stopping) return false;
        m_timers.emplace(due, timer_entry{std::move(task), std::move(guard), guarded});
    }
    wake();
    return true;
}

std::shared_ptr<void> detail::context::watch(native_handle handle, std::function<void()> ready)
{
    if (handle == no_handle || !ready) return {};
    // A concurrent unregister may close the original while the OS is waiting.
#ifdef _WIN32
    HANDLE copy = nullptr;
    if (!DuplicateHandle(GetCurrentProcess(), handle, GetCurrentProcess(),
                         &copy, 0, FALSE, DUPLICATE_SAME_ACCESS)) return {};
    std::shared_ptr<void> lifetime(copy, CloseHandle);
#else
    int copy = ::fcntl(handle, F_DUPFD_CLOEXEC, 0);
    if (copy < 0) return {};
    std::shared_ptr<void> lifetime(new int(copy), [](int* fd) { ::close(*fd); delete fd; });
#endif
    auto token = std::shared_ptr<void>(new char, [weak = weak_from_this()](char* p) {
        if (auto ctx = weak.lock()) {
            std::shared_ptr<wait_source> removed;
            {
                std::lock_guard lock(ctx->mutex);
                auto& waits = ctx->m_waits;
                auto it = std::find_if(waits.begin(), waits.end(),
                    [p](const auto& item) { return item->key == p; });
                if (it != waits.end()) {
                    removed = std::move(*it);
                    waits.erase(it);
                }
            }
            ctx->wake();
        }
        delete p;
    });
    auto entry = std::make_shared<wait_source>(
        wait_source{copy, std::move(lifetime), std::move(ready), token, token.get()});
    {
        std::lock_guard lock(mutex);
        if (stopping || m_waits.size() >= kMaxWaitSources) return {};
        m_waits.push_back(std::move(entry));
    }
    wake();
    return token;
}

void detail::context::waitForWork()
{
    decltype(m_waits) sources;
    long long timeout_ms = -1;   // -1: wait for something to happen

    {
        std::lock_guard<std::mutex> lock(mutex);
        if (!tasks.empty() || !deferred.empty() || (stopping && !incoming)) return;

        if (!stopping) sources = m_waits;

        // A timer deadline bounds the wait.
        if (!stopping && !m_timers.empty()) {
            const auto now = std::chrono::steady_clock::now();
            const auto due = m_timers.begin()->first;
            timeout_ms = due <= now
                ? 0
                : std::chrono::ceil<std::chrono::milliseconds>(due - now).count();
        }
    }

    timeout_ms = (std::min)(timeout_ms, 2147483647LL);
    size_t ready = sources.size();   // == size: nothing but the wakeup signalled

#ifdef _WIN32
    std::vector<HANDLE> handles;
    handles.reserve(1 + sources.size());
    handles.push_back(static_cast<HANDLE>(m_wakeHandle));
    for (const auto& s : sources) handles.push_back(static_cast<HANDLE>(s->handle));

    const DWORD result = WaitForMultipleObjects(
        static_cast<DWORD>(handles.size()), handles.data(), FALSE,
        timeout_ms < 0 ? INFINITE : static_cast<DWORD>(timeout_ms));

    if (result > WAIT_OBJECT_0 && result < WAIT_OBJECT_0 + handles.size())
        ready = result - WAIT_OBJECT_0 - 1;
#else
    std::vector<struct pollfd> fds;
    fds.reserve(1 + sources.size());
    fds.push_back({ m_wakeHandle, POLLIN, 0 });
    for (const auto& s : sources) fds.push_back({ s->handle, POLLIN, 0 });

    if (::poll(fds.data(), fds.size(), static_cast<int>(timeout_ms)) > 0) {
        if (fds[0].revents) {
            char drain[64];
            while (::read(m_wakeHandle, drain, sizeof drain) > 0) {}
        } else {
            for (size_t i = 1; i < fds.size(); ++i)
                if (fds[i].revents) { ready = i - 1; break; }
        }
    }
#endif

    if (ready < sources.size()) {
        auto& s = sources[ready];
        post([s] {
            if (!s->guard.expired()) s->onReady();
        });
    }
}

} // namespace scl2::event
