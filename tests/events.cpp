#include "thread.hpp"
#include "timer.hpp"

#include <stdexcept>
#include <string>
#include <future>
#include <optional>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

using namespace std::chrono_literals;

using namespace scl2::event;

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

struct source : object {
    signal<const std::string&> changed;
};

struct receiver : object {
    using object::object;
    void receive(const std::string& value) { result = value; }
    std::string result;
};

void lifetime()
{
    application app;
    source sender;
    receiver target;
    object::connect(&sender, &source::changed, &target, &receiver::receive);
    auto* parent = new object;
    for (int i = 0; i < 5; ++i) {
        auto* child = new receiver(parent);
        object::connect(&sender, &source::changed, child, &receiver::receive);
        child->destroyLater();
    }
    std::string value = "original";
    sender.changed.emit(value);
    value = "overwritten";
    delete parent;
    application::post([] { application::exit(); });
    app.run();
    CHECK(target.result == "original");
}

void workerLoop()
{
    application app;
    thread worker;
    source sender;
    receiver ui;
    auto* root = new receiver;
    auto* child = new receiver(root);
    auto handle = root->weakInvoker();
    std::vector<int> order;
    bool cleaned = false;
    object::connect(&sender, &source::changed, child, &receiver::receive);
    object::connect(&sender, &source::changed, &ui, [&](const std::string& s) {
        CHECK(ui.isCurrentThread());
        ui.receive(s);
    });
    CHECK(!child->moveToThread(&worker));
    CHECK(root->invoke([&] { order.push_back(1); }));
    CHECK(root->moveToThread(&worker));
    CHECK(child->belongsTo(worker));
    CHECK(!child->isCurrentThread());
    CHECK(worker.object::isCurrentThread());
    CHECK(!root->moveToThread(*event_loop::current()));
    CHECK(root->invoke(&receiver::receive, std::string("init")));
    sender.changed.emit("value");
    CHECK(worker.onFinishing([&] {
        CHECK(worker.isCurrentThread());
        CHECK(root->result == "init" && child->result == "value");
        cleaned = true;
        root->destroyLater();
        root->destroyLater();
    }));
    CHECK(handle.post([&] {
        CHECK(child->isCurrentThread() && worker.isCurrentThread());
        order.push_back(2);
        timer::singleShot(1ms, [&] {
            CHECK(worker.isCurrentThread());
            order.push_back(3);
            worker.quit();
        });
    }));
    object::connect(&worker, &thread::finished, [] { application::exit(); });
    worker.start();
    app.run();
    worker.join();
    CHECK(cleaned && ui.result == "value");
    CHECK((order == std::vector{1, 2, 3}));
    CHECK(!handle.post([] { CHECK(false); }));
    CHECK(!worker.post([] {}));
    worker.start();
    worker.quit();
    worker.join();
}

void migration()
{
    application app;
    thread worker;
    auto* root = new receiver;
    auto handle = root->weakInvoker();
    std::atomic_bool inside = false;
    int count = 0;
    std::promise<void> ready;
    auto ack = ready.get_future();
    worker.start();
    CHECK(root->invoke([&] {
        inside = true;
        CHECK(root->moveToThread(&worker));
        CHECK(worker.post([&] { ready.set_value(); }));
        CHECK(ack.wait_for(2s) == std::future_status::ready);
        CHECK(handle.post([&] {
            CHECK(count == 1000);
            root->destroyLater();
            worker.quit();
            application::exit();
        }));
        inside = false;
    }));
    for (int i = 0; i < 1000; ++i)
        CHECK(handle.post([&, i] {
            CHECK(!inside && worker.isCurrentThread());
            CHECK(count++ == i);
        }));
    app.run();
    worker.join();
    CHECK(count == 1000);
}

void externalLoop()
{
    std::thread external([] {
        event_loop loop;
        receiver r;
        timer clock(&r);
        clock.setSingleShot(true);
        object::connect(&clock, &timer::timeout, &r, [&] {
            CHECK(r.isCurrentThread());
            loop.quit(42);
        });
        clock.start(2ms);
        CHECK(loop.exec() == 42);
    });
    external.join();
}

void timerRouting()
{
    application app;
    thread worker;
    receiver ui;
    auto* root = new receiver;
    auto* clock = new timer(root);
    clock->setSingleShot(true);
    clock->start(1h);
    CHECK(!root->moveToThread(&worker));
    clock->stop();
    CHECK(root->moveToThread(&worker));
    bool notified = false;
    object::connect(clock, &timer::timeout, &ui, [&] {
        CHECK(ui.isCurrentThread());
        notified = true;
        worker.quit();
        application::exit();
    });
    CHECK(worker.onFinishing([root] { root->destroyLater(); }));
    CHECK(clock->invoke([clock] { clock->start(1ms); }));
    worker.start();
    app.run();
    worker.join();
    CHECK(notified);
}

void migrateWhilePosting()
{
    application app;
    thread worker;
    auto* root = new receiver;
    auto dest = root->weakInvoker();
    int count = 0;
    worker.start();
    std::promise<void> started;
    std::thread producer([&] {
        for (int i = 0; i < 2000; ++i) {
            CHECK(dest.post([&, i] {
                CHECK(worker.isCurrentThread());
                CHECK(count++ == i);
            }));
            if (i == 100) started.set_value();
        }
    });
    started.get_future().wait();
    CHECK(root->moveToThread(&worker));
    producer.join();
    CHECK(dest.post([&] {
        root->destroyLater();
        worker.quit();
    }));
    worker.join();
    CHECK(count == 2000);
}

void shutdownRace()
{
    application app;
    thread worker;
    auto* target = new receiver;
    auto weak = target->weakInvoker();
    CHECK(target->moveToThread(&worker));
    std::atomic_int calls = 0;
    std::atomic_bool destroyed = false;
    std::thread foreign([&] {
        while (weak.post([&] {
            CHECK(!destroyed);
            ++calls;
        })) std::this_thread::yield();
    });
    CHECK(worker.post([&] {
        delete target;
        destroyed = true;
        worker.quit();
    }));
    worker.start();
    foreign.join();
    worker.join();
    CHECK(destroyed && !weak.post([] {}));
}

#ifdef _WIN32
void nativeWait()
{
    event_loop loop;
    auto eventHandle = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(eventHandle);
    for (int i = 0; i < 100; ++i)
        CHECK(loop.watch(eventHandle, [] { CHECK(false); }));
    auto token = loop.watch(eventHandle, [&] { loop.quit(7); });
    CHECK(token);
    CHECK(SetEvent(eventHandle));
    CloseHandle(eventHandle);
    CHECK(loop.exec() == 7);
}
#endif

struct message : event { int value = 17; };
static_assert(!std::is_base_of_v<object, event>);
static_assert(std::has_virtual_destructor_v<event>);

struct observer : object {
    using object::object;
    std::function<void()> action;
    std::function<bool()> filter;
    void onEvent(event* e) override {
        CHECK(dynamic_cast<message*>(e) && static_cast<message*>(e)->value == 17);
        auto fn = action; // the callback can delete this observer
        if (fn) fn();
    }
    bool eventFilter(event*) override {
        auto fn = filter;
        return fn && fn();
    }
};

void broadcastMutation()
{
    message payload; // construction requires no loop
    application app;
    observer first, second;
    std::vector<int> log;
    auto* moved = new observer(&first);
    auto* removed = new observer(&first);
    auto* deferred = new observer(&first);
    auto* detached = new observer(&first);
    auto* erasedRoot = new observer;
    auto* alreadyVisited = new observer(&first);
    moved->action = [&] { log.push_back(3); };
    removed->action = deferred->action = erasedRoot->action = [] { CHECK(false); };
    detached->action = [&] { log.push_back(4); };
    alreadyVisited->action = [&] {
        log.push_back(5);
        alreadyVisited->setParent(&second);
    };
    second.action = [&] { log.push_back(2); };
    first.action = [&] {
        log.push_back(1);
        delete removed;
        delete erasedRoot;
        deferred->destroyLater();
        moved->setParent(&second);
        detached->setParent(nullptr);
        detached->setParent(&first);
        (new observer(&second))->action = [&] { log.push_back(6); };
    };
    application::dispatchEvent(&payload);
    CHECK((log == std::vector{1, 5, 2}));
    first.action = [&] { log.push_back(1); };
    log.clear();
    application::dispatchEvent(&payload);
    CHECK((log == std::vector{1, 4, 2, 3, 6, 5}));
    log.clear();
    second.onDispatch(&payload);
    CHECK((log == std::vector{2, 3, 6, 5}));
}

void filterAndReentry()
{
    event_loop loop;
    message payload;
    observer root, filter;
    auto* branch = new observer(&root);
    auto* leaf = new observer(branch);
    auto* sibling = new observer(&root);
    branch->installEventFilter(&filter);
    std::vector<int> log;
    root.action = [&] { log.push_back(1); };
    branch->action = [&] { log.push_back(2); };
    leaf->action = [&] { log.push_back(3); };
    sibling->action = [&] { log.push_back(4); };
    filter.filter = [&] { log.push_back(0); return true; };
    root.onDispatch(&payload);
    CHECK((log == std::vector{1, 0, 4}));
    log.clear();
    filter.filter = [&] { log.push_back(0); delete branch; return false; };
    root.onDispatch(&payload);
    CHECK((log == std::vector{1, 0, 4}));

    log.clear();
    auto* victim = new observer(&root);
    victim->action = [&] { log.push_back(5); delete victim; };
    (new observer(victim))->action = [] { CHECK(false); };
    root.action = [&] {
        log.push_back(1);
        sibling->onDispatch(&payload);
    };
    root.onDispatch(&payload);
    CHECK((log == std::vector{1, 4, 4, 5}));
}

void changedAncestorAndReusedAddress()
{
    event_loop loop;
    message payload;
    observer root, other;
    auto* branch = new observer(&root);
    auto* child = new observer(branch);
    auto* grandchild = new observer(child);
    std::optional<observer> slot(std::in_place, &root);
    int calls = 0;
    child->action = [&] {
        branch->setParent(&other);
        slot.emplace(&root).action = [&] { ++calls; };
    };
    grandchild->action = [&] { ++calls; };
    loop.dispatchEvent(&payload);
    CHECK(calls == 0);
    child->action = {};
    loop.dispatchEvent(&payload);
    CHECK(calls == 2);
}

void broadcastMigration()
{
    event_loop loop;
    message payload;
    thread worker;
    auto* root = new observer;
    auto* child = new observer(root);
    worker.start();
    bool delivered = false;
    root->action = [&] {
        CHECK(root->moveToThread(&worker));
        CHECK(root->invoke([&] {
            CHECK(worker.isCurrentThread());
            child->onDispatch(&payload);
            root->destroyLater();
            worker.quit();
        }));
    };
    child->action = [&] {
        CHECK(worker.isCurrentThread());
        delivered = true;
    };
    loop.dispatchEvent(&payload);
    worker.join();
    CHECK(delivered);
}

int main()
{
    broadcastMutation();
    filterAndReentry();
    changedAncestorAndReusedAddress();
    broadcastMigration();
    lifetime();
    workerLoop();
    migration();
    externalLoop();
    timerRouting();
    migrateWhilePosting();
    shutdownRace();
#ifdef _WIN32
    nativeWait();
#endif
}
