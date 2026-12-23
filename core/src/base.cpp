#include "base.hpp"

#include "app.hpp"

namespace scl2::event {


object::object(object* parent)
    : m_parent(parent)
{
    if (m_parent) {
        m_parent->m_children.push_back(this);
    } else application::registerRootObject(this);
}

object::~object()
{
    if (m_destroyPending) {
        m_destroyPending = false;
        application::unregisterDestroyLater(this);
    }

    // Unlink from every signal we are connected to, so none of them keeps a link
    // pointing at us. Slots already queued at this point are handled by the
    // guard captured inside their callable.
    for (const auto& weak : m_links) {
        if (auto conn = weak.lock()) conn->unlink();
    }
    m_links.clear();

    if (m_parent) {
        auto& siblings = m_parent->m_children;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), this), siblings.end());
    } else application::unregisterRootObject(this);

    // An object destruction also destroys all its children.
    // Each child removes itself from the vector.
    while (!m_children.empty()) delete m_children.back();
}

void object::setParent(object *new_parent)
{
    if (m_parent) {
        auto& siblings = m_parent->m_children;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), this), siblings.end());
    } else application::unregisterRootObject(this);

    if (new_parent) {
        new_parent->m_children.push_back(this);
    } else application::registerRootObject(this);

    m_parent = new_parent;
}

void object::onDispatch(event *e)
{
    for (object* filter : m_eventFilters) {
        if (filter->eventFilter(e)) return; // Event filtered, stop propagation
    }
    for (object* child : m_children) {
        child->onDispatch(e);
    }
}

void object::destroyLater()
{
    if (m_destroyPending) return;
    m_destroyPending = true;
    application::registerDestroyLater(this);
}

} // namespace scl2::event