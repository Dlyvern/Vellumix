#include "scene_selection.hpp"

namespace vlx::editor
{
    void SceneSelection::setScene(engine::Scene* scene)
    {
        m_scene = scene;
        m_entity = engine::Entity(scene, m_entity.getId());
        ++m_sceneSwitchCount;
    }

    void SceneSelection::select(engine::Entity entity)
    {
        m_entity = entity;
    }

    void SceneSelection::clear()
    {
        m_entity = {};
    }

    engine::Scene* SceneSelection::getScene() const
    {
        return m_scene;
    }

    engine::Entity SceneSelection::getEntity() const
    {
        return m_entity.isValid() ? m_entity : engine::Entity{};
    }

    uint32_t SceneSelection::getSceneSwitchCount() const
    {
        return m_sceneSwitchCount;
    }
} //namespace vlx::editor
