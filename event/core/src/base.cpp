#include "base.hpp"
#include "context.hpp"
#include "thread.hpp"

#include <unordered_set>

namespace scl2::event {

bool weak_invoker::post(std::move_only_function<void()> task) const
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

bool weak_invoker::postEvent(std::unique_ptr<event> e) const
{
    if (!e) return false;
    // post() checks the receiver again on the owning thread before entering here.
    return post([weak = m_target, payload = std::move(e)] {
        if (auto target = weak.lock()) target->instance->sendEvent(payload.get());
    });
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
        struct handoff {
            std::list<detail::context::delivery> tasks;
            detail::context::timer_queue timers;
        };
        handoff* parked = nullptr;
        if (source->inCallback) {
            auto pending = std::make_shared<handoff>();
            parked = pending.get();
            std::vector<std::shared_ptr<detail::target>> states;
            for (auto* node : tree) states.push_back(node->m_target);
            source->handoffs.emplace_back([destination, pending, states = std::move(states)] {
                {
                    std::lock_guard lock(destination->mutex);
                    for (auto& state : states) state->transit = nullptr;
                    destination->tasks.splice(destination->tasks.end(), pending->tasks);
                    destination->m_timers.merge(pending->timers);
                    --destination->incoming;
                }
                destination->wake();
            });
            ++destination->incoming;
        }
        auto& output = parked ? parked->tasks : destination->tasks;
        ++source->treeRevision;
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

        // Extract the original nodes to keep deadlines, guards and ordering.
        auto& timers = parked ? parked->timers : destination->m_timers;
        auto transferTimers = [&](auto& queue) {
            for (auto it = queue.begin(); it != queue.end();) {
                auto current = it++;
                const auto& entry = current->second;
                if (!entry.guard.expired() && targets.contains(entry.receiver.lock().get()))
                    timers.insert(queue.extract(current));
            }
        };
        transferTimers(source->firing);
        transferTimers(source->m_timers);
        for (auto* node : tree) {
            node->m_target->transit = parked ? &parked->tasks : nullptr;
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
    ++m_target->linkRevision;
    ++ctx->treeRevision;
}

void object::installEventFilter(object* filter)
{
    requireOwner();
    filter->requireOwner();
    m_eventFilters.push_back(filter->m_target);
}

// Filters can delete or move the receiver. Hold only its token across callbacks.
template<class Eligible>
bool object::deliverEvent(event* e, const std::shared_ptr<detail::target>& receiver,
                          const std::vector<std::weak_ptr<detail::target>>& filters,
                          Eligible eligible)
{
    if (!eligible()) return false;
    for (const auto& weak : filters) {
        weak_invoker filter;
        filter.m_target = weak;
        if (!filter.isCurrentThread()) continue;
        auto state = weak.lock();
        if (state->deleting) continue;
        if (state->instance->eventFilter(e) || !eligible()) return false;
    }
    receiver->instance->onEvent(e);
    return true;
}

bool object::sendEvent(event* e)
{
    if (!e || !isCurrentThread()) return false;
    auto ctx = event_loop::current()->m_context;
    auto state = m_target;
    auto filters = m_eventFilters;
    bool delivered = false;
    ctx->dispatch([&] {
        delivered = deliverEvent(e, state, filters, [&] {
            return state->alive && state->owner.load().lock() == ctx && !state->deleting;
        });
    });
    return delivered;
}

bool object::postEvent(std::unique_ptr<event> e)
{
    return weakInvoker().postEvent(std::move(e));
}

void object::broadcastEvent(event* e)
{
    requireOwner();
    broadcast(e, {m_target});
}

void object::broadcast(event* e, const std::vector<std::shared_ptr<detail::target>>& roots)
{
    if (!e || roots.empty()) return;
    auto ctx = event_loop::current()->m_context;

    // Snapshot the entire forest before any callback. Tokens identify the original
    // objects even if a handler deletes a node and reuses its address.
    constexpr size_t none = static_cast<size_t>(-1);
    struct entry {
        std::shared_ptr<detail::target> state;
        size_t parent;
        size_t linkRevision;
        std::vector<std::weak_ptr<detail::target>> filters;
        bool blocked = false;
    };
    std::vector<entry> nodes;
    std::vector<std::pair<object*, size_t>> pending;
    for (auto& root : roots) {
        pending.emplace_back(root->instance, none);
        while (!pending.empty()) {
            auto [node, parent] = pending.back();
            pending.pop_back();
            auto& state = node->m_target;
            if (state->deleting || !state->alive) continue;
            auto index = nodes.size();
            nodes.push_back({state, parent, state->linkRevision, node->m_eventFilters});
            for (auto it = node->m_children.rbegin(); it != node->m_children.rend(); ++it)
                pending.emplace_back(*it, index);
        }
    }

    const auto revision = ctx->treeRevision;
    auto eligible = [&](size_t index) {
        do {
            const auto& node = nodes[index];
            const auto& state = node.state;
            if (node.blocked || !state->alive || state->owner.load().lock() != ctx ||
                state->deleting || state->linkRevision != node.linkRevision) return false;
            if (revision == ctx->treeRevision) break;
            index = node.parent;
        } while (index != none);
        return true;
    };

    ctx->dispatch([&] {
        for (size_t i = 0; i < nodes.size(); ++i) {
            auto& node = nodes[i];
            node.blocked = (node.parent != none && nodes[node.parent].blocked) ||
                !deliverEvent(e, node.state, node.filters, [&] { return eligible(i); });
        }
    });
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
    ++ctx->treeRevision;
    ctx->wake();
}

} // namespace scl2::event
