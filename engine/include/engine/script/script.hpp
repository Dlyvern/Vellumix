#ifndef VLX_ENGINE_SCRIPT_SCRIPT_HPP
#define VLX_ENGINE_SCRIPT_SCRIPT_HPP

#include "engine/collision.hpp"
#include "engine/entity.hpp"
#include "engine/game_physics.hpp"
#include "engine/input/game_input.hpp"
#include "engine/script/script_materials.hpp"

#include <string_view>

namespace vlx::engine::script
{
    class Script
    {
    public:
        Script() = default;
        virtual ~Script() = default;
        Script(const Script&) = delete;
        Script& operator=(const Script&) = delete;

        virtual void onStart() {}
        virtual void onFixedUpdate([[maybe_unused]] float deltaTime) {}
        virtual void onUpdate([[maybe_unused]] float deltaTime) {}

        virtual void onCollisionStart([[maybe_unused]] const Collision& hit) {}
        virtual void onCollisionEnd([[maybe_unused]] Entity other) {}
        virtual void onTriggerEnter([[maybe_unused]] Entity other) {}
        virtual void onTriggerLeave([[maybe_unused]] Entity other) {}

        bool needsToBeUpdated{true};

    protected:
        Entity entity() const { return m_entity; }
        Scene& scene() const { return *m_entity.getScene(); }
        GameInput& input() const { return *m_input; }
        const platform::Input& rawInput() const { return m_input->getRaw(); }
        GamePhysics& physics() const { return *m_physics; }
        GameBody body();
        GameCharacter character();
        assets::AssetReference findMaterial(std::string_view name) const { return m_materials->get(name); }

    private:
        friend class ScriptRunner;

        Entity m_entity;
        GameInput* m_input{nullptr};
        GamePhysics* m_physics{nullptr};
        ScriptMaterials* m_materials{nullptr};
        bool m_hasWarnedAboutBody{false};
        bool m_hasWarnedAboutCharacter{false};
    };
} //namespace vlx::engine::script

#endif //VLX_ENGINE_SCRIPT_SCRIPT_HPP