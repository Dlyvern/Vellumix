#include "history/transform_change.hpp"

namespace vlx::editor::history
{
    TransformChange::TransformChange(engine::Entity entity, const engine::components::Transform& before, const engine::components::Transform& after) : m_entity(entity), m_before(before), m_after(after)
    {

    }

    void TransformChange::undo()
    {
        if(m_entity.isValid())
            m_entity.transform() = m_before;
    }

    void TransformChange::redo()
    {
        if(m_entity.isValid())
            m_entity.transform() = m_after;
    }

    bool TransformChange::absorb(const Change& newer)
    {
        const auto* other = dynamic_cast<const TransformChange*>(&newer);

        if(!other || other->m_entity.getScene() != m_entity.getScene() || other->m_entity.getId() != m_entity.getId())
            return false;

        m_after = other->m_after;
        return true;
    }

    bool TransformChange::hasTarget() const
    {
        return m_entity.isValid();
    }
} //namespace vlx::editor::history
