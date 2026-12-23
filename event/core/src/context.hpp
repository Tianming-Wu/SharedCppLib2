#pragma once

#include "event_loop.hpp"
#include <atomic>
#include <list>
#include <map>
#include <mutex>
#include <vector>

namespace scl2::event::detail {

struct context : std::enable_shared_from_this<context> {
    context();
    ~context();
    std::mutex mutex;
    std::vector<std::function<void()>> finalizers;
    bool stopping = false;
    size_t incoming = 0;
    // Owner-only. An unchanged tree needs no ancestry checks during broadcast.
    size_t treeRevision = 0;
    bool inCallback = false;
    std::vector<std::function<void()>> handoffs;
    bool completed = false;
    bool executing = false;
    std::atomic_int code{0};

    template<class F>
    void dispatch(F&& fn)
    {
        // Nested synchronous delivery shares the outer callback's handoff barrier.
        if (inCallback) return fn();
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

    struct delivery {
        std::shared_ptr<target> receiver;
        std::move_only_function<void()> call;
    };
    std::list<delivery> tasks, processing;
    std::vector<std::shared_ptr<target>> roots, deferred;

    bool post(std::function<void()> task);
    bool postAt(std::chrono::steady_clock::time_point due,
                std::function<void()> task, std::weak_ptr<void> guard,
                std::weak_ptr<target> receiver = {});
    std::shared_ptr<void> watch(native_handle handle, std::function<void()> ready);
    void quit(int value);
    void tick();
    void waitForWork();
    void destroyPending();

    // Callables due at a steady-clock deadline; `guarded` entries are dropped
    // once their guard has expired.
    struct timer_entry {
        std::function<void()> fire;
        std::weak_ptr<void> guard;
        bool guarded = false;
        std::weak_ptr<target> receiver;
    };
    using timer_queue = std::multimap<std::chrono::steady_clock::time_point, timer_entry>;
    timer_queue m_timers, firing;

    // Wakes the loop: a task was posted, exit was requested, or a handle was
    // added to m_waits. Safe from any thread.
    void wake();

    // Handles the loop waits on besides its own wakeup.
    struct wait_source {
        native_handle handle = no_handle;
        std::shared_ptr<void> lifetime;
        std::function<void()> onReady;
        std::weak_ptr<void> guard;
        void* key;
    };
    std::vector<std::shared_ptr<wait_source>> m_waits;


    // The object a wake() signals; the platform's own wait needs one.
    native_handle m_wakeHandle = no_handle;
#ifndef _WIN32
    int m_wakeWrite = -1;   // the writing end of the self-pipe
#endif

};

// Locking this token keeps only the routing data alive, never the object.
struct target {
    std::atomic<std::weak_ptr<context>> owner;
    std::atomic_bool alive{true};
    object* instance;
    // Protected by the destination queue mutex during an in-callback move.
    std::list<context::delivery>* transit = nullptr;
    size_t linkRevision = 0; // changes even when detached and reattached to the same parent
    bool deleting = false; // owner thread only
};

} // namespace scl2::event::detail
