#include "base.hpp"
#include "context.hpp"
#include "thread.hpp"

#include <unordered_set>

namespace scl2::event {

bool weak_invoker::post(std::function<void()> task) const
{
    auto target = m_target.lock();
    if (!target || !task) return false;

    while (auto ctx = target->owner.load().lock()) {
        {
            std::lock_guard lock(ctx->mutex);
            // A move locks both queues. Retry if we waited on the old one.
            if (target->owner.load().lock() != ctx) continue;
            if (!target->alive || ctx->stopping) return false;
            auto& queue = target->transit ? *target->transit : ctx->tasks;
            queue.push_back({target, std::move(task)});
        }
        ctx->wake();
        return true;
    }
    return false;
}

bool weak_invoker::isCurrentThread() const
{
    auto* loop = event_loop::current();
    auto target = m_target.lock();
    if (!loop || !target || !target->alive) return false;
    std::lock_guard lock(loop->m_context->mutex);
    return target->owner.load().lock() == loop->m_context && !target->transit;
}

object::object(object* parent)
    : m_parent(parent), m_target(std::make_shared<detail::target>())
{
    auto* loop = event_loop::current();
    if (!loop) throw std::logic_error("Create an application or event_loop before objects");
    m_target->instance = this;
    m_target->owner.store(loop->m_context);
    if (parent) {
        parent->requireOwner();
        parent->m_children.push_back(this);
    } else {
        std::lock_guard lock(loop->m_context->mutex);
        loop->m_context->roots.push_back(m_target);
    }
}

object::~object()
{
    // Like all mutations of the tree, destruction belongs to the owner.
    m_target->alive = false;
    for (const auto& weak : m_links)
        if (auto conn = weak.lock()) conn->unlink();

    if (m_parent) {
        std::erase(m_parent->m_children, this);
    } else if (auto ctx = m_target->owner.load().lock()) {
        std::lock_guard lock(ctx->mutex);
        std::erase(ctx->roots, m_target);
    }
    while (!m_children.empty()) delete m_children.back();
}

weak_invoker object::weakInvoker() const
{
    weak_invoker handle;
    handle.m_target = m_target;
    return handle;
}

bool object::isCurrentThread() const { return weakInvoker().isCurrentThread(); }

void object::requireOwner() const
{
    if (!isCurrentThread()) throw std::logic_error("Operation requires the object's thread");
}

bool object::belongsTo(const thread& target) const
{
    return m_target->owner.load().lock() == target.m_context.load();
}

bool object::moveToThread(thread* target)
{
    return target && moveTo(target->m_context.load());
}

bool object::moveToThread(event_loop& target) { return moveTo(target.m_context); }

bool object::moveTo(const std::shared_ptr<detail::context>& destination)
{
    if (!isCurrentThread() || m_parent) return false;
    auto source = m_target->owner.load().lock();
    if (source == destination) return true;

    std::vector<object*> tree{this};
    std::unordered_set<detail::target*> targets;
    for (size_t i = 0; i < tree.size(); ++i) {
        auto* node = tree[i];
        if (node->m_target->deleting || !node->canMove()) return false;
        targets.insert(node->m_target.get());
        tree.insert(tree.end(), node->m_children.begin(), node->m_children.end());
    }

    {
        std::scoped_lock lock(source->mutex, destination->mutex);
        if (destination->stopping) return false;
        destination->roots.reserve(destination->roots.size() + 1);
        // Do not let a running destination enter the object while the
        // originating callback is still on its stack. Park only this tree.
        std::list<detail::context::delivery>* parked = nullptr;
        if (source->inCallback) {
            auto pending = std::make_shared<std::list<detail::context::delivery>>();
            parked = pending.get();
            std::vector<std::shared_ptr<detail::target>> states;
            for (auto* node : tree) states.push_back(node->m_target);
            source->handoffs.emplace_back([destination, pending, states = std::move(states)] {
                {
                    std::lock_guard lock(destination->mutex);
                    for (auto& state : states) state->transit = nullptr;
                    destination->tasks.splice(destination->tasks.end(), *pending);
                    --destination->incoming;
                }
                destination->wake();
            });
            ++destination->incoming;
        }
        auto& output = parked ? *parked : destination->tasks;
        destination->roots.push_back(m_target);
        std::erase(source->roots, m_target);

        // Keep FIFO across the in-progress tick and the next one.
        auto transfer = [&](auto& queue) {
            for (auto it = queue.begin(); it != queue.end();) {
                auto current = it++;
                if (targets.contains(current->receiver.get()))
                    output.splice(output.end(), queue, current);
            }
        };
        transfer(source->processing);
        transfer(source->tasks);
        for (auto* node : tree) {
            node->m_target->transit = parked;
            node->m_target->owner.store(destination);
        }
    }
    destination->wake();
    return true;
}

void object::setParent(object* parent)
{
    requireOwner();
    if (parent == m_parent) return;
    if (parent) parent->requireOwner();
    for (auto* ancestor = parent; ancestor; ancestor = ancestor->m_parent)
        if (ancestor == this) throw std::logic_error("Cyclic parent");

    auto ctx = m_target->owner.load().lock();
    std::lock_guard lock(ctx->mutex);
    if (parent) parent->m_children.push_back(this);
    else ctx->roots.push_back(m_target);
    if (m_parent) std::erase(m_parent->m_children, this);
    else std::erase(ctx->roots, m_target);
    m_parent = parent;
}

void object::installEventFilter(object* filter)
{
    requireOwner();
    filter->requireOwner();
    m_eventFilters.push_back(filter->m_target);
}

void object::onDispatch(event* e)
{
    requireOwner();
    auto self = weakInvoker();
    auto filters = m_eventFilters;
    for (auto& weak : filters) {
        weak_invoker handle;
        handle.m_target = weak;
        if (handle.isCurrentThread() && weak.lock()->instance->eventFilter(e)) return;
        if (!self.isCurrentThread()) return;
    }
    std::vector<weak_invoker> children;
    for (auto* child : m_children) children.push_back(child->weakInvoker());
    for (auto& handle : children) {
        if (!self.isCurrentThread()) return;
        if (handle.isCurrentThread()) {
            auto* child = handle.m_target.lock()->instance;
            if (child->parent() == this) child->onDispatch(e);
        }
    }
}

void object::destroyLater()
{
    if (!isCurrentThread()) {
        invoke([this] { destroyLater(); });
        return;
    }
    if (m_target->deleting) return;
    auto ctx = m_target->owner.load().lock();
    ctx->deferred.push_back(m_target);
    m_target->deleting = true;
    ctx->wake();
}

} // namespace scl2::event
