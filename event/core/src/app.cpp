#include "app.hpp"
#include "base.hpp"
#include "context.hpp"

#include <SharedCppLib2/platform.hpp>

namespace scl2::event {

namespace {
    std::atomic<std::shared_ptr<detail::context>> mainContext;
}

std::atomic<application*> application::s_instance{ nullptr };

application::application(int, char**) : application() {}
application::application(int, wchar_t**) : application() {}

application::application()
{
    application* expected = nullptr;
    if (!s_instance.compare_exchange_strong(expected, this))
        throw std::runtime_error("Only one instance of application is allowed.");
    mainContext.store(m_loop.m_context);
}

application::~application()
{
    mainContext.store(nullptr);
    s_instance.store(nullptr);
}

int application::run() { return m_loop.exec(); }
void application::tick() { m_loop.m_context->tick(); }
void application::waitForWork() { m_loop.m_context->waitForWork(); }

bool application::sendEvent(object* receiver, event* e)
{
    return receiver && receiver->sendEvent(e);
}

bool application::postEvent(object* receiver, std::unique_ptr<event> e)
{
    return receiver && receiver->postEvent(std::move(e));
}

void application::broadcastEvent(event* e)
{
    if (auto* loop = event_loop::current()) loop->broadcastEvent(e);
}

void application::post(std::function<void()> task)
{
    if (auto ctx = mainContext.load()) ctx->post(std::move(task));
}

void application::postAt(std::chrono::steady_clock::time_point due,
                         std::weak_ptr<void> guard, std::function<void()> task)
{
    if (auto ctx = mainContext.load()) ctx->postAt(due, std::move(task), std::move(guard));
}

std::shared_ptr<void> application::watch(native_handle handle, std::function<void()> ready)
{
    auto ctx = mainContext.load();
    return ctx ? ctx->watch(handle, std::move(ready)) : nullptr;
}

fs::path application::applicationPath() { return platform::executable_path(); }
fs::path application::applicationDir() { return platform::executable_dir(); }

void application::exit(int code)
{
    if (auto ctx = mainContext.load()) ctx->quit(code);
}

void application::setReturnCode(int code)
{
    if (auto ctx = mainContext.load()) ctx->code = code;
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

} // namespace scl2::event
