#ifndef VLX_EDITOR_PLAY_SESSION_HPP
#define VLX_EDITOR_PLAY_SESSION_HPP

#include "engine/input/input_map.hpp"
#include "engine/model_loader.hpp"
#include "engine/scene.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/simulation.hpp"
#include "engine/world.hpp"

#include <functional>

namespace vlx::editor
{
    enum class PlayState
    {
        Stopped,
        Playing,
        Paused
    };

    class PlaySession
    {
    public:
        PlaySession(engine::World& world, engine::ModelLoader& models, const engine::script::ScriptRegistry& registry, engine::InputMap& inputMap, engine::Scene& edited);
        PlaySession(const PlaySession&) = delete;
        PlaySession& operator=(const PlaySession&) = delete;

        void start();
        void stop();
        void togglePause();
        void step();
        void update(float deltaTime, const platform::Input& input);

        PlayState getState() const;
        bool isPlaying() const;
        bool wantsMouseLocked() const;

        std::function<void(engine::Scene& shown)> onSceneChanged;

    private:
        void show(engine::Scene& scene);

        engine::World& m_world;
        engine::ModelLoader& m_models;
        const engine::script::ScriptRegistry& m_registry;
        engine::InputMap& m_inputMap;
        engine::Scene& m_edited;
        engine::Scene* m_copy{nullptr};
        engine::Simulation m_simulation;
        bool m_paused{false};
        bool m_stepRequested{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_PLAY_SESSION_HPP
