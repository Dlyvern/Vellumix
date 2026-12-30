#ifndef VLX_EDITOR_HISTORY_PARENT_CHANGE_HPP
#define VLX_EDITOR_HISTORY_PARENT_CHANGE_HPP

#include "change.hpp"

#include "engine/scene.hpp"
#include "engine/components/transform.hpp"

#include <cstddef>

namespace vlx::editor::history
{
    class ParentChange final : public Change
    {
    public:
        struct State
        {
            engine::Entity parent;
            size_t siblingIndex{0};
            engine::components::Transform transform;
        };

        ParentChange(engine::Entity entity, const State& before, const State& after);

        void undo() override;
        void redo() override;
        bool absorb(const Change& newer) override;
        bool hasTarget() const override;

        static State capture(engine::Entity entity);

    private:
        void apply(const State& state);

        engine::Entity m_entity;
        State m_before;
        State m_after;
    };
} //namespace vlx::editor::history

#endif //VLX_EDITOR_HISTORY_PARENT_CHANGE_HPP
