#ifndef VLX_EDITOR_SCENE_SELECTION_HPP
#define VLX_EDITOR_SCENE_SELECTION_HPP

#include "engine/scene.hpp"

#include <cstdint>

namespace vlx::editor
{
    class SceneSelection
    {
    public:
        void setScene(engine::Scene* scene);
        void select(engine::Entity entity);
        void clear();

        engine::Scene* getScene() const;
        engine::Entity getEntity() const;
        uint32_t getSceneSwitchCount() const;

    private:
        engine::Scene* m_scene{nullptr};
        engine::Entity m_entity;
        uint32_t m_sceneSwitchCount{0};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SCENE_SELECTION_HPP
