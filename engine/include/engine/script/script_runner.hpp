#ifndef VLX_ENGINE_SCRIPT_SCRIPT_RUNNER_HPP
#define VLX_ENGINE_SCRIPT_SCRIPT_RUNNER_HPP

#include "script_materials.hpp"
#include "script_registry.hpp"

#include "engine/scene.hpp"
#include "engine/touch_list.hpp"

#include <cstdint>
#include <memory>
#include <span>
#include <vector>

namespace vlx::engine::script
{
    class ScriptRunner
    {
    public:
        void start(Scene& scene, const ScriptRegistry& registry, GameInput& input, GamePhysics& physics, ScriptMaterials materials = {});
        void add(Entity entity, std::unique_ptr<Script> script);
        void fixedUpdate(float deltaTime);
        void update(float deltaTime);
        void tellTouches(std::span<const TouchChange> changes);
        void stop();

    private:
        struct Slot
        {
            std::unique_ptr<Script> script;
            bool started{false};
        };

        struct Untold
        {
            const Script* script{nullptr};
            Entity other;
            bool isTrigger{false};

            bool operator==(const Untold&) const = default;
        };

        void addNewScripts();
        void addScriptsOf(Entity entity);
        void startNewScripts();
        void tell(Script& script, const TouchChange& change);

        Scene* m_scene{nullptr};
        const ScriptRegistry* m_registry{nullptr};
        GameInput* m_input{nullptr};
        GamePhysics* m_physics{nullptr};
        ScriptMaterials m_materials;
        uint64_t m_revision{0};
        std::vector<EntityId> m_knownEntities;
        std::vector<Slot> m_slots;
        std::vector<TouchChange> m_touches;
        std::vector<Untold> m_untold;
    };
} //namespace vlx::engine::script

#endif //VLX_ENGINE_SCRIPT_SCRIPT_RUNNER_HPP
