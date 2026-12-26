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
} //namespace vlx::editor::history
