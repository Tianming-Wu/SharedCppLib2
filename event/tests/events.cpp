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
#else
#include <unistd.h>
#endif

using namespace std::chrono_literals;

using namespace scl2::event;

#include "diagnostics.hpp"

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
    clock->start(1ms);
    auto deadline = clock->deadline();
    CHECK(root->moveToThread(&worker));
    bool notified = false;
    object::connect(clock, &timer::timeout, &ui, [&] {
        CHECK(ui.isCurrentThread());
        notified = true;
        worker.quit();
        application::exit();
    });
    CHECK(worker.onFinishing([root] { root->destroyLater(); }));
    CHECK(clock->invoke([clock, deadline] { CHECK(clock->deadline() == deadline); }));
    worker.start();
    app.run();
    worker.join();
    CHECK(notified);
}

void migrateDueTimer()
{
    application app;
    thread worker;
    auto* clock = new timer;
    clock->setSingleShot(true);
    bool fired = false;
    worker.start();
    timer::singleShot(0ms, [&] {
        CHECK(clock->moveToThread(&worker));
        application::exit();
    });
    object::connect(clock, &timer::timeout, clock, [&] {
        CHECK(worker.isCurrentThread() && !fired);
        fired = true;
        clock->destroyLater();
        worker.quit();
    });
    clock->start(0ms);
    app.run();
    worker.join();
    CHECK(fired);
}

void asyncResults()
{
    application app;
    thread worker;
    struct calculator : object {
        int twice(std::unique_ptr<int> n) const { return *n * 2; }
    };
    auto* target = new calculator;
    auto answer = target->invokeAsync(&calculator::twice, std::make_unique<int>(21));
    CHECK(target->moveToThread(&worker));
    auto failed = target->invokeAsync([] { throw std::runtime_error("from worker"); });
    auto owner = target->invokeAsync([&] { return worker.isCurrentThread(); });
    CHECK(answer.wait_for(0ms) == std::future_status::timeout);
    CHECK(worker.onFinishing([target] { target->destroyLater(); }));
    worker.start();
    worker.quit();
    worker.join();
    CHECK(answer.get() == 42 && owner.get());
    bool caught = false;
    try { failed.get(); }
    catch (const std::runtime_error& error) { caught = std::string(error.what()) == "from worker"; }
    CHECK(caught);

    auto* victim = new object;
    auto canceled = victim->invokeAsync([] { return 7; });
    delete victim;
    application::exit();
    app.run();
    object stopped;
    auto rejected = stopped.invokeAsync([] { return 8; });
    for (auto* future : {&canceled, &rejected}) {
        CHECK(future->wait_for(0ms) == std::future_status::ready);
        bool broken = false;
        try { future->get(); }
        catch (const std::future_error& error) { broken = error.code() == std::future_errc::broken_promise; }
        CHECK(broken);
    }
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
#else
void nativeWait()
{
    event_loop loop;
    int fds[2];
    CHECK(::pipe(fds) == 0);
    for (int i = 0; i < 100; ++i)
        CHECK(loop.watch(fds[0], [] { CHECK(false); }));
    auto token = loop.watch(fds[0], [&] { loop.quit(7); });
    CHECK(token);
    // The registration duplicates the descriptor and survives closing the original.
    CHECK(::close(fds[0]) == 0);
    CHECK(::write(fds[1], "x", 1) == 1);
    CHECK(loop.exec() == 7);
    CHECK(::close(fds[1]) == 0);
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

struct owned_message : message {
    explicit owned_message(int& destroyed) : destroyed(destroyed) {}
    ~owned_message() override { ++destroyed; }
    owned_message(const owned_message&) = delete;
    int& destroyed;
};

void targetedEvents()
{
    int destroyed = 0;
    application app;
    observer root, child(&root), other, filter;
    message payload;
    std::vector<int> log;
    root.action = [&] { log.push_back(1); };
    child.action = [&] { log.push_back(2); };
    other.action = [&] { log.push_back(3); };
    root.installEventFilter(&filter);
    filter.filter = [&] { log.push_back(0); return false; };
    CHECK(application::sendEvent(&root, &payload));
    CHECK((log == std::vector{0, 1}));
    log.clear();
    CHECK(!root.sendEvent(nullptr));
    CHECK(!application::sendEvent(nullptr, &payload));
    CHECK(!root.postEvent(nullptr));
    CHECK(!application::postEvent(nullptr, std::make_unique<owned_message>(destroyed)));
    CHECK(destroyed == 1);
    filter.filter = [&] { log.push_back(0); return true; };
    CHECK(!root.sendEvent(&payload));
    CHECK((log == std::vector{0}));
    log.clear();
    filter.filter = [&] { log.push_back(0); return false; };
    CHECK(application::postEvent(&root, std::make_unique<owned_message>(destroyed)));
    CHECK(root.invoke([&] { log.push_back(4); }));
    CHECK(child.postEvent(std::make_unique<owned_message>(destroyed)));
    CHECK(log.empty());
    application::post([] { application::exit(); });
    app.run();
    CHECK((log == std::vector{0, 1, 4, 2}));
    CHECK(destroyed == 3);
    CHECK(!root.postEvent(std::make_unique<owned_message>(destroyed)));
    CHECK(destroyed == 4);
}

void canceledEvents()
{
    int destroyed = 0;
    event_loop loop;
    message payload;
    observer filter;
    auto* victim = new observer;
    victim->action = [] { CHECK(false); };
    auto dest = victim->weakInvoker();
    CHECK(dest.postEvent(std::make_unique<owned_message>(destroyed)));
    victim->installEventFilter(&filter);
    filter.filter = [&] { delete victim; return false; };
    CHECK(!victim->sendEvent(&payload));
    CHECK(!dest.postEvent(std::make_unique<owned_message>(destroyed)));
    auto* deferred = new observer;
    deferred->action = [] { CHECK(false); };
    CHECK(deferred->postEvent(std::make_unique<owned_message>(destroyed)));
    deferred->destroyLater();
    CHECK(!deferred->sendEvent(&payload));
    loop.quit();
    loop.exec();
    CHECK(destroyed == 3);
}

void eventMigration()
{
    application app;
    thread worker;
    message payload;
    auto* root = new observer;
    auto dest = root->weakInvoker();
    int calls = 0;
    int destroyed = 0;
    root->action = [&] {
        CHECK(worker.isCurrentThread());
        ++calls;
    };
    CHECK(root->postEvent(std::make_unique<owned_message>(destroyed)));
    CHECK(root->moveToThread(&worker));
    CHECK(!application::sendEvent(root, &payload));
    CHECK(dest.postEvent(std::make_unique<owned_message>(destroyed)));
    CHECK(worker.onFinishing([root] { root->destroyLater(); }));
    worker.start();
    worker.quit();
    worker.join();
    CHECK(calls == 2 && destroyed == 2);
    CHECK(!dest.postEvent(std::make_unique<owned_message>(destroyed)));
    CHECK(destroyed == 3);
}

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
    application::broadcastEvent(&payload);
    CHECK((log == std::vector{1, 5, 2}));
    first.action = [&] { log.push_back(1); };
    log.clear();
    application::broadcastEvent(&payload);
    CHECK((log == std::vector{1, 4, 2, 3, 6, 5}));
    log.clear();
    second.broadcastEvent(&payload);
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
    root.broadcastEvent(&payload);
    CHECK((log == std::vector{1, 0, 4}));
    log.clear();
    filter.filter = [&] { log.push_back(0); delete branch; return false; };
    root.broadcastEvent(&payload);
    CHECK((log == std::vector{1, 0, 4}));

    log.clear();
    auto* victim = new observer(&root);
    victim->action = [&] { log.push_back(5); delete victim; };
    (new observer(victim))->action = [] { CHECK(false); };
    root.action = [&] {
        log.push_back(1);
        sibling->broadcastEvent(&payload);
    };
    root.broadcastEvent(&payload);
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
    loop.broadcastEvent(&payload);
    CHECK(calls == 0);
    child->action = {};
    loop.broadcastEvent(&payload);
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
            child->broadcastEvent(&payload);
            root->destroyLater();
            worker.quit();
        }));
    };
    child->action = [&] {
        CHECK(worker.isCurrentThread());
        delivered = true;
    };
    loop.broadcastEvent(&payload);
    worker.join();
    CHECK(delivered);
}

int main()
{
    testDiagnostics();
    const char* stage = "startup";
    try {
        RUN_TEST(targetedEvents);
        RUN_TEST(canceledEvents);
        RUN_TEST(eventMigration);
        RUN_TEST(broadcastMutation);
        RUN_TEST(filterAndReentry);
        RUN_TEST(changedAncestorAndReusedAddress);
        RUN_TEST(broadcastMigration);
        RUN_TEST(lifetime);
        RUN_TEST(workerLoop);
        RUN_TEST(migration);
        RUN_TEST(externalLoop);
        RUN_TEST(timerRouting);
        RUN_TEST(migrateDueTimer);
        RUN_TEST(asyncResults);
        RUN_TEST(migrateWhilePosting);
        RUN_TEST(shutdownRace);
        RUN_TEST(nativeWait);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s: %s\n", stage, e.what());
        return 1;
    } catch (...) {
        std::fprintf(stderr, "%s: unknown exception\n", stage);
        return 1;
    }
}
