#ifndef VLX_EDITOR_PLAY_SESSION_HPP
#define VLX_EDITOR_PLAY_SESSION_HPP

#include "engine/assets/asset_database.hpp"
#include "engine/input/input_map.hpp"
#include "engine/model_loader.hpp"
#include "engine/played_world.hpp"
#include "engine/scene.hpp"
#include "engine/script/script_materials.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/simulation.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "engine/world.hpp"
#include "engine/world_loading_settings.hpp"

#include "vellumix/math/math.hpp"

#include <functional>
#include <vector>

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
        PlaySession(engine::World& world, engine::ModelLoader& models, const engine::assets::AssetDatabase& database, engine::FileStreamer& streamer, const engine::script::ScriptRegistry& registry, engine::InputMap& inputMap, engine::Scene& edited);
        PlaySession(const PlaySession&) = delete;
        PlaySession& operator=(const PlaySession&) = delete;

        void setWorldLoading(const engine::WorldLoadingSettings& settings);

        void start(std::vector<engine::PlayedCell> cells, const math::Vec3& freeCamera);
        void stop();
        void togglePause();
        void step();
        void update(float deltaTime, const platform::Input& input, const math::Vec3& freeCamera);

        PlayState getState() const;
        bool isPlaying() const;
        bool isWaiting() const;
        bool wantsMouseLocked() const;
        const engine::PlayedWorld& getPlayedWorld() const;

        std::function<void(engine::Scene& shown)> onSceneChanged;

    private:
        math::Vec3 findViewer(const math::Vec3& freeCamera) const;
        void simulate(float deltaTime, const platform::Input& input);
        void show(engine::Scene& scene);

        engine::World& m_world;
        engine::ModelLoader& m_models;
        const engine::assets::AssetDatabase& m_database;
        const engine::script::ScriptRegistry& m_registry;
        engine::InputMap& m_inputMap;
        engine::Scene& m_edited;
        engine::Scene* m_copy{nullptr};
        engine::script::ScriptMaterials m_materials;
        engine::PlayedWorld m_playedWorld;
        engine::Simulation m_simulation;
        bool m_started{false};
        bool m_waiting{false};
        bool m_paused{false};
        bool m_stepRequested{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_PLAY_SESSION_HPP
