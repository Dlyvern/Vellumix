#ifndef VLX_GAME_GAME_HPP
#define VLX_GAME_GAME_HPP

#include "engine/asset_store.hpp"
#include "engine/camera.hpp"
#include "engine/game_libraries.hpp"
#include "engine/game_pack.hpp"
#include "engine/input/input_map.hpp"
#include "engine/model_loader.hpp"
#include "engine/played_world.hpp"
#include "engine/renderer.hpp"
#include "engine/scene.hpp"
#include "engine/script/script_materials.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/settings/settings.hpp"
#include "engine/simulation.hpp"
#include "engine/streaming/file_streamer.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/math/math.hpp"
#include "vellumix/platform/window.hpp"

#include <filesystem>
#include <memory>
#include <string>

namespace vlx::game
{
    class Game
    {
    public:
        explicit Game(std::string name);
        ~Game();
        Game(const Game&) = delete;
        Game& operator=(const Game&) = delete;

        bool start(const std::filesystem::path& folder);
        void run();

    private:
        bool openPack(const std::filesystem::path& folder);
        void readSettings();
        bool loadScripts(const std::filesystem::path& folder);
        bool openWindow();
        bool startGraphicsCard();
        bool createRenderer();
        bool openScene();

        void applyVsync();
        void addEmptyPicture();
        math::Vec3 findViewer();
        bool finishLoading();
        void simulate(float seconds);
        void update(float seconds);
        bool fail(const std::string& text) const;

        const std::string m_name;
        std::unique_ptr<engine::GamePack> m_pack;
        engine::Settings m_settings;

        std::unique_ptr<platform::Window> m_window;
        std::unique_ptr<gpu::Device> m_device;
        std::unique_ptr<gpu::Swapchain> m_swapchain;
        std::unique_ptr<graph::RenderGraph> m_renderGraph;

        core::ThreadPool m_threadPool;
        engine::FileStreamer m_streamer;
        engine::AssetStore m_assets;
        std::unique_ptr<engine::ModelLoader> m_models;
        std::unique_ptr<engine::Renderer> m_renderer;

        engine::script::ScriptRegistry m_scripts;
        engine::InputMap m_inputMap;
        engine::GameLibraries m_libraries{m_scripts, m_inputMap};
        engine::script::ScriptMaterials m_materials;

        engine::Scene m_scene{"Main"};
        engine::Camera m_camera;
        std::unique_ptr<engine::PlayedWorld> m_playedWorld;
        engine::Simulation m_simulation;
        bool m_isPreparing{false};
        bool m_isLoaded{false};
        bool m_isWaiting{false};
    };
} //namespace vlx::game

#endif //VLX_GAME_GAME_HPP
