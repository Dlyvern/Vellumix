#ifndef VLX_EDITOR_HISTORY_TRANSFORM_CHANGE_HPP
#define VLX_EDITOR_HISTORY_TRANSFORM_CHANGE_HPP

#include "change.hpp"

#include "engine/scene.hpp"
#include "engine/components/transform.hpp"

namespace vlx::editor::history
{
    class TransformChange final : public Change
    {
    public:
        TransformChange(engine::Entity entity, const engine::components::Transform& before, const engine::components::Transform& after);

        void undo() override;
        void redo() override;
        bool absorb(const Change& newer) override;
        bool hasTarget() const override;

    private:
        engine::Entity m_entity;
        engine::components::Transform m_before;
        engine::components::Transform m_after;
    };
} //namespace vlx::editor::history

#endif //VLX_EDITOR_HISTORY_TRANSFORM_CHANGE_HPP
