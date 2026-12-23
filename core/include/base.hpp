#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <tuple>
#include <memory>
#include <mutex>
#include <algorithm>
#include <functional>
#include <future>
#include <utility>
#include <type_traits>
#include <stdexcept>

#include "app.hpp"

namespace scl2::event {

class object;
class event;

// Empty base of signal<>. signal is a class template, so connections and
// callers need a non-template type to hold a pointer to it; a base pointer is
// nicer than void*.
class sigbase {};

// Type-erased identity of a slot, used to match a connection on disconnect.
// A slot is normally a pointer to a member function, which is not convertible
// to void*, so it is stored together with a per-type comparer. The comparer
// itself doubles as the type tag: each instantiation is a distinct function.
class slot_id {
public:
    slot_id() = default;

    template<typename T>
    static slot_id of(T value) {
        slot_id id;
        id.m_storage = std::make_shared<T>(std::move(value));
        id.m_equals = [](const void* a, const void* b) {
            return *static_cast<const T*>(a) == *static_cast<const T*>(b);
        };
        return id;
    }

    bool operator==(const slot_id& other) const {
        if (m_equals != other.m_equals) return false;
        if (!m_storage || !other.m_storage) return m_storage == other.m_storage;
        return m_equals(m_storage.get(), other.m_storage.get());
    }

    explicit operator bool() const { return static_cast<bool>(m_storage); }

private:
    std::shared_ptr<void> m_storage;
    bool (*m_equals)(const void*, const void*) = nullptr;
};

// Copy into foreign callbacks while the receiver is alive. No dereference
// of the receiver is needed to enqueue, including after destruction.
class weak_invoker {
    friend class object;
    std::weak_ptr<detail::target> m_target;
public:
    bool post(std::move_only_function<void()> task) const;
    bool postEvent(std::unique_ptr<event> e) const;
    bool isCurrentThread() const;
};

// One signal-to-slot link. Strongly owned by the signal; the receiver keeps a
// weak reference so it can unlink itself when it is destroyed.
struct connection {
    weak_invoker destination;
    object* receiver = nullptr;      // nullptr for free-function connections
    slot_id slot;                    // slot identity, only used to match on disconnect
    std::shared_ptr<void> callable;  // type-erased std::function<void(Args...)>
    std::function<void()> unlink;    // removes this link from its signal
};

template<typename... Args>
class signal : public sigbase {
    friend class object;

    // A parameterless signal is written signal<>; signal<void> is not a valid
    // instantiation (there is no std::tuple<void>). Catch it here so the user
    // gets this message instead of "invalid parameter type 'void'".
    static_assert(!(sizeof...(Args) == 1 && std::is_same_v<std::tuple<Args...>, std::tuple<void>>),
        "scl2::event::signal: use signal<> for a signal with no arguments, not signal<void>");

    // A queued const T& needs its own value even when the caller passes a temporary.
    using arg_tuple = std::tuple<std::decay_t<Args>...>;

public:
    signal() = default;
    ~signal() = default;

    // A signal is per-instance wiring, not part of the owner's value. Copying
    // (or moving) never carries the connections over -- the new signal starts
    // unconnected -- and assignment leaves the destination's own connections
    // untouched. This keeps a class that owns a signal copyable even though the
    // signal itself holds a mutex.
    signal(const signal&) {}
    signal& operator=(const signal&) noexcept { return *this; }

    // Always queue. Context-free callbacks retain application routing.
    void emit(Args... args) {
        deliver(false, std::forward<Args>(args)...);
    }

    // Synchronous for local slots. Foreign receivers are always queued.
    void inline_emit(Args... args) {
        deliver(true, std::forward<Args>(args)...);
    }

private:
    void deliver(bool direct, Args... args) {
        for (const auto& conn : snapshot()) {
            auto fn = std::static_pointer_cast<std::function<void(Args...)>>(conn->callable);
            if (direct && (!conn->receiver || conn->destination.isCurrentThread())) {
                (*fn)(args...);
                continue;
            }
            auto task = [fn, values = arg_tuple(args...)]() mutable { std::apply(*fn, values); };
            if (conn->receiver) conn->destination.post(std::move(task));
            else application::post(std::move(task));
        }
    }

    using slot_t = std::shared_ptr<void>;

    struct wiring {
        std::mutex mutex;
        std::vector<std::shared_ptr<connection>> links;
    };
    std::shared_ptr<wiring> m_wiring = std::make_shared<wiring>();

    auto snapshot() const {
        std::lock_guard lock(m_wiring->mutex);
        return m_wiring->links;
    }

protected:

    // Registers a connection and hands it back, so the receiver side can keep a
    // weak reference and unlink itself when it is destroyed.
    std::shared_ptr<connection> ec_connect(object* receiver, slot_id slot, slot_t callable, weak_invoker dest = {}) {
        auto conn = std::make_shared<connection>();
        conn->receiver = receiver;
        conn->destination = dest;
        conn->slot = std::move(slot);
        conn->callable = std::move(callable);

        // A receiver can be torn down concurrently with the signal.
        conn->unlink = [weak = std::weak_ptr(m_wiring), raw = conn.get()] {
            if (auto state = weak.lock()) {
                std::lock_guard lock(state->mutex);
                std::erase_if(state->links, [raw](const auto& c) { return c.get() == raw; });
            }
        };

        {
            std::lock_guard<std::mutex> lock(m_wiring->mutex);
            m_wiring->links.push_back(conn);
        }
        return conn;
    }

    void ec_disconnect(object* receiver, slot_id slot) {
        std::lock_guard<std::mutex> lock(m_wiring->mutex);
        // only remove the first one found, if multiple connections exist, only one will be removed.
        auto it = std::find_if(m_wiring->links.begin(), m_wiring->links.end(),
            [receiver, slot](const std::shared_ptr<connection>& conn) {
                return conn->receiver == receiver && conn->slot == slot;
            });
        
        if (it != m_wiring->links.end()) {
            m_wiring->links.erase(it);
        }
    }

    void ec_disconnect_all(object* receiver, slot_id slot) {
        std::lock_guard<std::mutex> lock(m_wiring->mutex);
        std::erase_if(m_wiring->links,
            [receiver, slot](const std::shared_ptr<connection>& conn) {
                return conn->receiver == receiver && conn->slot == slot;
            });
    }
};

class object {
public:
    explicit object(object* parent = nullptr);
    virtual ~object();
    object(const object&) = delete;
    object& operator=(const object&) = delete;

    bool belongsTo(const thread& target) const;
    bool moveToThread(thread* target);
    bool moveToThread(event_loop& target);
    bool isCurrentThread() const;
    weak_invoker weakInvoker() const;
    bool invoke(std::move_only_function<void()> task) const {
        return weakInvoker().post(std::move(task));
    }

    template<class T, class Method, class... Args>
        requires std::is_function_v<Method>
    bool invoke(Method T::*method, Args&&... args) {
        auto* self = dynamic_cast<T*>(this);
        if (!self || !method) return false;
        return invoke([fn = std::bind_front(method, self, std::forward<Args>(args)...)]() mutable {
            std::move(fn)();
        });
    }

    /// Always queued. Rejection or discarding the call breaks the promise.
    template<class F>
        requires std::invocable<std::decay_t<F>&>
    auto invokeAsync(F&& fn) {
        using result = std::invoke_result_t<std::decay_t<F>&>;
        std::packaged_task<result()> task(std::forward<F>(fn));
        auto future = task.get_future();
        invoke(std::move(task));
        return future;
    }

    template<class T, class Method, class... Args>
        requires std::is_function_v<Method>
    auto invokeAsync(Method T::*method, Args&&... args) {
        auto* self = dynamic_cast<T*>(this);
        if (!self || !method) throw std::invalid_argument("Invalid receiver or method");
        return invokeAsync([fn = std::bind_front(method, self, std::forward<Args>(args)...)]()
                           mutable -> decltype(auto) { return std::move(fn)(); });
    }

    object* parent() const { return m_parent; }
    void setParent(object* new_parent);

    virtual std::string_view friendlyName() const { return "object"; }
    virtual std::string_view objectName() const { return "object"; }

    // Event handling, override this to handle events.
    virtual void onEvent([[maybe_unused]] event* e) {}
    
    /// Borrow e for one immediate delivery. True iff onEvent ran.
    bool sendEvent(event* e);
    /// Queue one owned event, even on the owner thread. True iff accepted.
    bool postEvent(std::unique_ptr<event> e);
    /// Synchronous broadcast to this subtree. The caller owns the event.
    void broadcastEvent(event* e);

    void installEventFilter(object* filter);

    // use installEventFilter to install this object as a filter to another object.
    // return true to filter, false to let it pass through.
    // You can process the event and also not filter it. Feel free to do so.
    virtual bool eventFilter([[maybe_unused]] event* e) { return false; }

    void addChild(object* child) { child->setParent(this); }

    // Deferred until the end of an owner tick. Duplicate safe.
    void destroyLater();


    // Again the critial part of the signal system.
    // This function construct a callable function which receives the same argument set
    // as the signal, and register it to the signal.

    // connect to a member function of the receiver object.
    // Usage: object::connect(sender, &Sender::targetSignal, receiver, &Receiver::slot);
    template<typename Sender, typename... Args, typename Receiver, typename... SlotArgs>
        requires std::derived_from<Receiver, object>
    static void connect(std::type_identity_t<Sender>* sender, signal<Args...> Sender::* mb_signal,
        Receiver* receiver, void (Receiver::*slot)(SlotArgs...))
    {
        signal<Args...>* ec_signal = &(sender->*mb_signal);

        auto callable = std::make_shared<std::function<void(Args...)>>(
            [receiver, slot](Args... args) {
                auto values = std::forward_as_tuple(args...);
                [&]<size_t... Is>(std::index_sequence<Is...>) {
                    std::invoke(slot, receiver, std::get<Is>(values)...);
                }(std::make_index_sequence<sizeof...(SlotArgs)>{});
            });
        receiver->linkConnection(ec_signal->ec_connect(
            receiver, slot_id::of(slot), callable, receiver->weakInvoker()));
    }

    template<typename Sender, typename... Args, typename Callable>
        requires std::is_invocable_v<Callable, Args...>
    static void connect(std::type_identity_t<Sender>* sender, signal<Args...> Sender::* member,
                        object* receiver, Callable&& callable)
    {
        auto fn = std::make_shared<std::function<void(Args...)>>(std::forward<Callable>(callable));
        receiver->linkConnection((sender->*member).ec_connect(
            receiver, {}, fn, receiver->weakInvoker()));
    }

    // connect to a free function, lambda or std::function object.
    template<typename Sender, typename... Args, typename Callable>
        requires std::is_invocable_v<Callable, Args...>
    static void connect(std::type_identity_t<Sender>* sender, signal<Args...> Sender::* mb_signal, Callable&& callable)
    {
        signal<Args...>* ec_signal = &(sender->*mb_signal);

        auto callable_ptr = std::make_shared<std::function<void(Args...)>>(std::forward<Callable>(callable));
        ec_signal->ec_connect(nullptr, {}, callable_ptr);
    }


    // Disconnect a signal from a member function of the receiver object.
    // If multiple connections exist for the same pair of signal and slot, only one of them will
    // be disconnect. If you want to disconnect all of them, use disconnect_all.

    template<typename Sender, typename... Args, typename Receiver, typename... SlotArgs>
        requires std::derived_from<Receiver, object>
    static void disconnect(std::type_identity_t<Sender>* sender, signal<Args...> Sender::* mb_signal,
        Receiver* receiver, void (Receiver::*slot)(SlotArgs...))
    {
        signal<Args...>* ec_signal = &(sender->*mb_signal);
        ec_signal->ec_disconnect(receiver, slot_id::of(slot));
    }

    template<typename Sender, typename... Args, typename Receiver, typename... SlotArgs>
        requires std::derived_from<Receiver, object>
    static void disconnect_all(std::type_identity_t<Sender>* sender, signal<Args...> Sender::* mb_signal,
        Receiver* receiver, void (Receiver::*slot)(SlotArgs...))
    {
        signal<Args...>* ec_signal = &(sender->*mb_signal);
        ec_signal->ec_disconnect_all(receiver, slot_id::of(slot));
    }


private:
    friend class event_loop;
    friend class timer;
    template<class Eligible>
    static bool deliverEvent(event* e, const std::shared_ptr<detail::target>& receiver,
                             const std::vector<std::weak_ptr<detail::target>>& filters,
                             Eligible eligible);
    static void broadcast(event* e, const std::vector<std::shared_ptr<detail::target>>& roots);

    object* m_parent = nullptr;
    std::vector<object*> m_children;

    std::vector<std::weak_ptr<detail::target>> m_eventFilters;
    std::shared_ptr<detail::target> m_target;
    bool moveTo(const std::shared_ptr<detail::context>& destination);
    std::mutex m_linkMutex;

protected:
    virtual bool canMove() const { return true; }
    void requireOwner() const;

private:
    // Weak references to the connections that use this object as their receiver.
    // The signal owns them strongly, so when the signal dies these expire and
    // are pruned lazily; when this object dies, ~object uses them to unlink
    // itself from every signal it is connected to.
    std::vector<std::weak_ptr<connection>> m_links;

    void linkConnection(const std::shared_ptr<connection>& conn) {
        std::lock_guard lock(m_linkMutex);
        std::erase_if(m_links, [](const std::weak_ptr<connection>& w) { return w.expired(); });
        m_links.push_back(conn);
    }
};

// An event has no parent or thread affinity. Handlers borrow it only for the call.
class event {
public:
    virtual ~event() = default;
    virtual std::string_view friendlyName() const { return "event"; }
    virtual std::string_view objectName() const { return "event"; }
};

} // namespace scl2::event
