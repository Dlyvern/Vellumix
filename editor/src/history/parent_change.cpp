#include "history/parent_change.hpp"

namespace vlx::editor::history
{
    ParentChange::ParentChange(engine::Entity entity, const State& before, const State& after) : m_entity(entity), m_before(before), m_after(after)
    {

    }

    ParentChange::State ParentChange::capture(engine::Entity entity)
    {
        return {entity.getParent(), entity.getSiblingIndex(), entity.transform()};
    }

    void ParentChange::undo()
    {
        apply(m_before);
    }

    void ParentChange::redo()
    {
        apply(m_after);
    }

    void ParentChange::apply(const State& state)
    {
        if(!m_entity.isValid() || m_entity.getParent().getId() == state.parent.getId())
            return;

        if(m_entity.setParent(state.parent, state.siblingIndex))
            m_entity.transform() = state.transform;
    }

    bool ParentChange::absorb(const Change&)
    {
        return false;
    }

    bool ParentChange::hasTarget() const
    {
        const auto isUsable = [](engine::Entity parent) { return !parent.getScene() || parent.isValid(); };
        return m_entity.isValid() && isUsable(m_before.parent) && isUsable(m_after.parent);
    }
} //namespace vlx::editor::history
