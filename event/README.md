# SharedCppLib2 event subsystem

The same source tree builds in three configurations. Run these from the
SharedCppLib2 root, using a separate build and install directory for each.

| Configuration | Configure | Installed targets |
|---|---|---|
| Default | `cmake -S . -B build/plain` | Ordinary `SharedCppLib2::` targets only |
| Integrated | `cmake -S . -B build/full -DSCL2_BUILD_EVENT=ON` | Ordinary targets plus `scl2event::core`, `scl2event::utils`, `scl2event::i18n` and, on Windows, `scl2event::pipe` |
| Standalone | `cmake -S event -B build/standalone` | `scl2event::core` and `scl2event::utils` without SharedCppLib2 |

For example, add `-DSCL2EVENT_BUILD_TESTS=ON` when configuring the integrated
build, then run:

```sh
cmake --build build/full --config Release
ctest --test-dir build/full -C Release --output-on-failure
cmake --install build/full --config Release --prefix build/prefix
```

Point a consuming project at that prefix with `CMAKE_PREFIX_PATH`. On
Windows the installed package supports a mix of ordinary and event modules:

```cmake
find_package(SharedCppLib2 CONFIG REQUIRED)
find_package(scl2event CONFIG REQUIRED)
target_link_libraries(myapp PRIVATE SharedCppLib2::json SharedCppLib2::serial
    scl2event::i18n scl2event::pipe)
```

Include `<SharedCppLib2/event/base.hpp>` or the umbrella
`<SharedCppLib2/event/evs.hpp>` for core and utilities. The adapters have
their own headers. Ordinary modules have one ABI in both parent builds.
Remove the old `SCL2_EVENT_SUBSYSTEM` definition and rebuild clients in a
clean prefix to avoid stale headers or libraries. The integrated build
uses `platform` for the executable path. Standalone resolves `argv[0]` against
the working directory when supplied, or returns an empty path otherwise.

## Adapters

- `<SharedCppLib2/event/language.hpp>` provides `language_source`. Construct
  it with a live `::i18n&` and load through `source.load(code)`. Success
  queues `languageChanged` with a copy of the code and synchronously broadcasts
  `language_change` on the current loop. Direct translator loads bypass the
  adapter. The translator stays on its original thread. This does not monitor
  system preferences or make the singleton thread-safe.
- `<SharedCppLib2/event/pipe_reader.hpp>` provides one-shot Windows read
  readiness for a connected `scl2::pipe::client` or `server_client`.
  Call `reader.start(connection)` on the owning loop. While active, keep the
  connection alive and do not read, move or reset it. `cancel()` can wake the
  reader from another thread. On `readyRead`, consume the ordinary connection
  buffer with `readAll()` and rearm if needed. `failed` reports a Win32 code.
  `reader.stop()` silently cancels and settles the outstanding read.
  Completion and cancellation use the loop's native waits without a waiting
  thread. Each active reader uses two or three wait slots.

See [the integration test](tests/integration.cpp) for both adapters.

## Threads and delivery

Create an `application` on the main thread before constructing objects. A
plain `scl2::event::thread` runs a loop by default. A custom `run()` can do
one-shot work or call `exec()` between setup and teardown. In a foreign
`std::thread`, construct an `event_loop` before local objects and call
`loop.exec()`. Only one loop may be bound to a thread. Nested loops are
unsupported.

```cpp
namespace se = scl2::event;
se::application app;
se::thread worker;
auto* session = new MediaSessionWorker;  // no parent
if (!session->moveToThread(&worker)) {
    delete session;
    return 1;
}
worker.onFinishing([session] {
    session->shutdown();
    session->destroyLater();
});
session->invoke(&MediaSessionWorker::init);
worker.start();

// Connect UI events and run the main loop.
int result = app.run();
worker.quit();
worker.join();
return result;
```

- `application::post` always targets the main thread. `worker.post` targets
  the managed thread. The controller object itself still belongs to its
  creator, so `worker.invoke` usually runs on the main thread.
- `object::invoke` and `signal::emit` queue work on the receiver's loop.
  Use `object::connect(sender, &Sender::changed, receiver, lambda)` to
  give a lambda a destination and lifetime. Without a receiver, queued
  signals go to the application. `inline_emit` calls local and context-free
  slots directly and queues foreign slots. Queued arguments are copied by
  value. Pointers and views still borrow their underlying data.
- Only the owner may mutate or destroy an object. Keep both endpoints alive
  during connect/disconnect. A direct C++ member call always runs on the
  caller thread. Use `isCurrentThread()` or `belongsTo(worker)` to check.
- Move a root from its owner to a thread (even before the first start) or
  a live loop. Children and pending object deliveries follow in FIFO order.
  Active timers follow with their original deadlines, including firings
  already due in the current batch. Stop directory watches and pipe readers before moving.
  Cross-thread parenting,
  moving a child alone and moving a pending deletion are rejected. After
  success, stop accessing the tree on the old thread. Moves inside a queued
  callback defer delivery until that callback returns. Never block that
  callback waiting for the moved object or joining the destination.
- `quit()` closes admission and wakes the default loop. It drains accepted
  ordinary tasks, skips future deadlines and runs `onFinishing` callbacks
  before the final deferred deletes. Explicitly arrange cleanup of roots.
  A custom run without exec does not dispatch queued work. `requestStop()`
  is a cooperative flag. Join before destruction. A restart creates a fresh
  context, so old handles and objects do not attach to the next run.
- A successful post means accepted, not guaranteed delivery. Destruction
  cancels outstanding object callbacks. Handle exceptions inside callbacks.

### Results from the worker

`auto result = session->invokeAsync(&MediaSessionWorker::queryStatus);`
returns a `std::future`. The call is always queued. The future receives the
return value or the exception thrown by the method. A rejected call, or a
queued call discarded after receiver destruction, reports
`std::future_errc::broken_promise` when the task is released. An unstarted
loop keeps accepted calls pending. Never wait on the receiver thread for
its own queued work or introduce a cycle between waiting threads.

### Sending, posting and broadcasting events

An `event` is a polymorphic payload with no parent or thread affinity.
Handlers borrow the event for the duration of the call. For an event type
`Refresh` derived from `se::event` and an object named `session`:

```cpp
Refresh refresh;
session.sendEvent(&refresh);                     // only session, now
session.postEvent(std::make_unique<Refresh>());   // only session, queued
session.broadcastEvent(&refresh);                // session and its descendants
se::application::broadcastEvent(&refresh);       // every root on this loop
```

- `sendEvent` is synchronous and returns true if `onEvent` ran. It returns
  false on the wrong thread, a null event, filtering or a disappearing
  receiver. It never blocks waiting for a different thread.
- `postEvent` always queues, even on the owner thread. It takes a
  `std::unique_ptr<event>`, also on rejection. True means queued. The
  event follows the receiver across moves in the same FIFO as `invoke`.
  It is released after handling or when discarded. Own the data inside
  an asynchronous event as well. Use `dest.postEvent(...)` on a saved
  `weakInvoker()` if an external callback can outlive the receiver.
- `application::sendEvent(&session, &refresh)` and
  `application::postEvent(&session, std::make_unique<Refresh>())` are
  equivalent to the corresponding object calls. Keep the receiver alive
  for the call. The application overloads reject a null receiver.
- `broadcastEvent` borrows one event synchronously on the current thread.
  The object form visits a subtree. The application and event loop forms
  visit the entire local forest. No event is forwarded to other loops.

Broadcast snapshots the forest and filter lists before invoking user code.
It visits parents before children in insertion order. A filter returning
`true` skips the target and its subtree. Otherwise `onEvent(&e)` runs once.
New nodes wait for the next broadcast. Deletion, deferred deletion, a change
of parent or a move to another loop skips the remaining deliveries in that
subtree. A nested broadcast takes its own snapshot.

### External callbacks

Take the handle once while the object is alive. The external callback can
copy a raw pointer into a task, but only the delivered task may use it.

```cpp
auto dest = session->weakInvoker();
auto callback = [dest, session] {
    dest.post([session] { session->refresh(); });
};
```

The handle keeps no object alive. Delivery checks the token on the owner
thread, serialized with destruction. Calling `session->invoke(...)` from
a late callback would already dereference a potentially dead object.
Revoke external subscriptions during shutdown as well.

Build with `-DSCL2EVENT_BUILD_TESTS=ON` and run `ctest --test-dir build -C Debug`.
