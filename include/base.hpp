#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <tuple>
#include <memory>
#include <mutex>
#include <algorithm>
#include <functional>
#include <utility>
#include <type_traits>
#include <stdexcept>

#include "app.hpp"

namespace scl2::event {

class object;
class event;

// Empty base of signal<>. signal is a class template, so connections and
// callers need a non-template type to hold a pointer to it; a base pointer is
// nicer than void*. A signal is not an object: it is just a member of its
// owner, and its identity is given by the owner pointer plus the member pointer
// used at connect time.
class sigbase {
};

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

// One signal-to-slot link. Strongly owned by the signal; the receiver keeps a
// weak reference so it can unlink itself when it is destroyed.
struct connection {
    object* receiver = nullptr;      // nullptr for free-function connections
    sigbase* signal = nullptr;       // the signal this link belongs to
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

    using arg_tuple = std::tuple<Args...>;

public:
    signal() = default;
    ~signal() = default;

    // A signal is per-instance wiring, not part of the owner's value. Copying
    // (or moving) never carries the connections over -- the new signal starts
    // unconnected -- and assignment leaves the destination's own connections
    // untouched. This keeps a class that owns a signal copyable even though the
    // signal itself holds a mutex.
    signal(const signal&) noexcept {}
    signal& operator=(const signal&) noexcept { return *this; }

    // Deferred emission: slots are NOT called here. Every connection is queued
    // on the application and run on the event-loop thread in a later tick().
    // Safe to call from any thread.
    void emit(Args... args) {
        arg_tuple tuple(std::forward<Args>(args)...);

        std::vector<slot_t> callables;
        {
            std::lock_guard<std::mutex> lock(m_connMutex);
            callables.reserve(ec_connections.size());
            for (const auto& conn : ec_connections) callables.push_back(conn->callable);
        }

        for (const auto& erased : callables) {
            auto callable = std::static_pointer_cast<std::function<void(Args...)>>(erased);
            application::post([callable, tuple] { std::apply(*callable, tuple); });
        }
    }

    // Direct emission: slots are called immediately on the calling thread.
    // Not synchronised with connect/disconnect; use it only where you know the
    // calling context is safe (typically while already on the event-loop thread).
    void inline_emit(Args... args) {
        for (const auto& conn : ec_connections) {
            auto callable = std::static_pointer_cast<std::function<void(Args...)>>(conn->callable);
            (*callable)(std::forward<Args>(args)...);
        }
    }

private:
    using slot_t = std::shared_ptr<void>;

    std::vector<std::shared_ptr<connection>> ec_connections;
    mutable std::mutex m_connMutex;   // guards ec_connections

protected:

    // Registers a connection and hands it back, so the receiver side can keep a
    // weak reference and unlink itself when it is destroyed.
    std::shared_ptr<connection> ec_connect(object* receiver, slot_id slot, slot_t callable) {
        auto conn = std::make_shared<connection>();
        conn->receiver = receiver;
        conn->signal = this;
        conn->slot = std::move(slot);
        conn->callable = std::move(callable);

        // The unlink closure keeps a raw pointer (not a shared_ptr) to this very
        // record, to avoid a reference cycle. As long as the record is alive its
        // signal is alive too, so `this` stays valid.
        connection* raw = conn.get();
        conn->unlink = [this, raw] {
            std::lock_guard<std::mutex> lock(m_connMutex);
            std::erase_if(ec_connections,
                [raw](const std::shared_ptr<connection>& c) { return c.get() == raw; });
        };

        {
            std::lock_guard<std::mutex> lock(m_connMutex);
            ec_connections.push_back(conn);
        }
        return conn;
    }

    void ec_disconnect(object* receiver, slot_id slot) {
        std::lock_guard<std::mutex> lock(m_connMutex);
        // only remove the first one found, if multiple connections exist, only one will be removed.
        auto it = std::find_if(ec_connections.begin(), ec_connections.end(),
            [receiver, slot](const std::shared_ptr<connection>& conn) {
                return conn->receiver == receiver && conn->slot == slot;
            });
        
        if (it != ec_connections.end()) {
            ec_connections.erase(it);
        }
    }

    void ec_disconnect_all(object* receiver, slot_id slot) {
        std::lock_guard<std::mutex> lock(m_connMutex);
        std::erase_if(ec_connections,
            [receiver, slot](const std::shared_ptr<connection>& conn) {
                return conn->receiver == receiver && conn->slot == slot;
            });
    }
};

class object {
public:
    object(object* parent = nullptr);
    virtual ~object();

    object* parent() const { return m_parent; }
    void setParent(object* new_parent);

    virtual std::string_view friendlyName() const { return "object"; }
    virtual std::string_view objectName() const { return "object"; }

    // Event handling, override this to handle events.
    virtual void onEvent([[maybe_unused]] event* e) {}
    
    void onDispatch(event* e);

    void installEventFilter(object* filter) { m_eventFilters.push_back(filter); }

    // use installEventFilter to install this object as a filter to another object.
    // return true to filter, false to let it pass through.
    // You can process the event and also not filter it. Feel free to do so.
    virtual bool eventFilter([[maybe_unused]] event* e) { return false; }

    void addChild(object* child) { child->setParent(this); }

    // destroy in the next tick. Duplicate safe.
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

        // Tie the connection to the receiver's lifetime: the guard expires when
        // the receiver is destroyed, so a queued slot can safely skip it.
        auto guard = std::weak_ptr<void>(receiver->m_lifeToken);

        auto callable = std::make_shared<std::function<void(Args...)>>(
            [receiver, slot, guard](Args... args) {
                if (guard.expired()) return; // receiver already destroyed

                if constexpr (sizeof...(SlotArgs) == 0) {
                    // slot does not contain parameter, call slot directly.
                    (reinterpret_cast<Receiver*>(receiver)->*slot)();
                } else {
                    // pack the arguments as tuple
                    auto args_tuple = std::make_tuple(std::forward<Args>(args)...);

                    // use index sequence to extract the first N parameters
                    [&]<size_t... Is>(std::index_sequence<Is...>) {
                        (reinterpret_cast<Receiver*>(receiver)->*slot)(
                            std::get<Is>(args_tuple)...
                        );
                    }(std::make_index_sequence<sizeof...(SlotArgs)>{});
                }
            }
        );

        auto conn = ec_signal->ec_connect(receiver, slot_id::of(slot), callable);
        receiver->linkConnection(conn);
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
    object* m_parent = nullptr;
    std::vector<object*> m_children;

    std::vector<object*> m_eventFilters;

    // Set while this object sits in the application's deferred-deletion queue,
    // so destroyLater() is idempotent and ~object can unqueue itself.
    bool m_destroyPending = false;

    // Shared with signal connections (as a weak_ptr) so a queued slot can tell
    // whether its receiver is still alive before it runs.
    std::shared_ptr<void> m_lifeToken = std::make_shared<char>();

    // Weak references to the connections that use this object as their receiver.
    // The signal owns them strongly, so when the signal dies these expire and
    // are pruned lazily; when this object dies, ~object uses them to unlink
    // itself from every signal it is connected to.
    std::vector<std::weak_ptr<connection>> m_links;

    void linkConnection(const std::shared_ptr<connection>& conn) {
        std::erase_if(m_links, [](const std::weak_ptr<connection>& w) { return w.expired(); });
        m_links.push_back(conn);
    }
};

class event : public object {
public:
    event(object* parent = nullptr) : object(parent) {}


    virtual std::string_view friendlyName() const override { return "event"; }
    virtual std::string_view objectName() const override { return "event"; }



};


} // namespace scl2::event