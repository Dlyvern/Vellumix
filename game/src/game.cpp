#include "game.hpp"

#include "player_settings.hpp"

#include "engine/scene_file.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/graph/render_graph_pass.hpp"
#include "vellumix/platform/error_message.hpp"
#include "vellumix/platform/frame_limiter.hpp"
#include "vellumix/platform/shared_library.hpp"
#include "vellumix/platform/user_directory.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <format>
#include <system_error>
#include <utility>

namespace vlx::game
{
    Game::Game(std::string name) : m_name(std::move(name))
    {

    }

    Game::~Game()
    {
        m_simulation.stop();

        if(m_device)
            m_device->waitIdle();
    }

    bool Game::start(const std::filesystem::path& folder)
    {
        return openPack(folder) && loadScripts(folder) && openWindow() && startGraphicsCard() && createRenderer() && openScene();
    }

    bool Game::openPack(const std::filesystem::path& folder)
    {
        const std::string name = m_name + std::string(engine::GamePack::k_extension);
        const std::filesystem::path file = folder / core::fromUtf8(name);
        std::error_code error;

        if(!std::filesystem::exists(file, error))
            return fail(std::format("{} is missing.\n\nIt has to be in the same folder as the game. Copy the whole folder of the game, not only the program.", name));

        m_pack = engine::GamePack::open(file);

        if(!m_pack)
            return fail(std::format("{} is damaged or was made by another version of Vellumix.\n\nCopy the folder of the game again, or build the game again.", name));

        readSettings();
        return true;
    }

    void Game::readSettings()
    {
        const std::filesystem::path folder = platform::getUserConfigDirectory();
        const std::filesystem::path file = folder.empty() ? folder : folder / core::fromUtf8(m_name) / "settings.ini";
        m_settings = openPlayerSettings(m_name, m_pack->readSettings(), file).getSettings();
    }

    bool Game::loadScripts(const std::filesystem::path& folder)
    {
        for(const std::string& library : m_pack->readLibraries())
        {
            const std::filesystem::path file = platform::SharedLibrary::getFileName(library);

            if(!m_libraries.load(folder / file))
                return fail(std::format("{} is missing or damaged.\n\nIt has to be in the same folder as the game. Copy the whole folder of the game, not only the program.", core::toUtf8(file)));

            VLX_INFO("Loaded the scripts of {}", core::toUtf8(file));
        }

        m_materials = m_pack->readScriptMaterials();
        return true;
    }

    bool Game::openWindow()
    {
        platform::WindowDesc windowDesc;
        windowDesc.title = m_name;
        windowDesc.width = m_settings.window.resolution.width;
        windowDesc.height = m_settings.window.resolution.height;
        windowDesc.hiddenOnCreation = true;
        windowDesc.fullscreen = m_settings.window.mode == engine::WindowSettings::Mode::Fullscreen;
        windowDesc.centered = true;
        m_window = platform::Window::create(windowDesc);

        if(!m_window)
            return fail("The window of the game could not be opened.\n\nThe log of the game says why.");

        return true;
    }

    bool Game::startGraphicsCard()
    {
        gpu::DeviceDesc deviceDesc;
        deviceDesc.applicationName = m_name;
        deviceDesc.gpuName = m_settings.gpu;

        if(const std::filesystem::path folder = platform::getUserCacheDirectory(); !folder.empty())
            deviceDesc.savedPipelines = folder / "Vellumix" / "Games" / core::fromUtf8(m_name) / "Pipelines";

#ifdef VLX_DEBUG
        deviceDesc.useValidation = true;
#endif
        m_device = gpu::Device::create(deviceDesc);

        if(!m_device && !deviceDesc.gpuName.empty())
        {
            VLX_WARN("\"{}\" could not be started, choosing a graphics card automatically", deviceDesc.gpuName);
            deviceDesc.gpuName.clear();
            m_device = gpu::Device::create(deviceDesc);
        }

        m_swapchain = m_device ? gpu::Swapchain::create(*m_device, *m_window) : nullptr;
        m_renderGraph = m_swapchain ? graph::RenderGraph::create(*m_device, *m_swapchain) : nullptr;

        if(!m_renderGraph)
            return fail("The graphics card could not be started.\n\nThe game needs a graphics card with Vulkan and a current driver.");

        applyVsync();
        return true;
    }

    bool Game::createRenderer()
    {
        addEmptyPicture();

        m_models = std::make_unique<engine::ModelLoader>(*m_device, m_assets, *m_pack, m_streamer, m_threadPool);
        m_models->setTextureQuality(m_settings.textureQuality);
        m_models->setTextureStreaming(m_settings.textureStreaming);
        m_models->setOpenScenes({&m_scene});

        m_renderer = engine::Renderer::create(*m_device, *m_renderGraph, m_assets, m_streamer, m_threadPool, m_renderGraph->getBackbuffer());

        if(!m_renderer)
            return fail("The picture of the game could not be prepared.\n\nThe folder \"shaders\" has to be beside the game. The log of the game says more.");

        m_renderer->setSettings(m_settings);
        m_renderer->setScene(&m_scene);
        m_renderer->setCamera(&m_camera);
        m_renderer->getSceneRenderer().setFarWorld(&m_models->getFarWorld());

        engine::Pipelines& pipelines = m_renderer->getPipelines();
        pipelines.setAutomatic(m_settings.shaders.compileAtStart);
        pipelines.setWhenMissing(m_settings.shaders.whenMissing);
        return true;
    }

    bool Game::openScene()
    {
        for(engine::SceneProgram& program : m_pack->readPrograms())
            m_assets.getPrograms().add(std::move(program));

        const engine::assets::AssetId scene = m_pack->getStartScene();

        if(!engine::loadScene(*m_pack, scene, m_scene, *m_models))
            return fail("The start scene could not be read.\n\nThe log of the game says why.");

        if(!m_scene.getActiveCamera().isValid())
            return fail("The start scene has no camera, so the game has nothing to show.\n\nOpen the scene in Vellumix, add a Camera where the game should start, save the scene and build the game again.");

        m_models->keepLoaded(m_materials.getIds());
        m_models->getFarWorld().open(m_pack->findFarCells(scene));
        m_playedWorld = std::make_unique<engine::PlayedWorld>(m_streamer, m_models->makePlayedModels());
        m_playedWorld->setDistanceShare(m_settings.world.getDistanceShare());
        m_playedWorld->setWhenMissing(m_settings.world.whenMissing);
        m_playedWorld->start(m_scene, m_pack->findCells(scene), findViewer());

        m_renderer->getSceneRenderer().openProbeFile(*m_pack, scene);
        return true;
    }

    void Game::applyVsync()
    {
        if(m_settings.vsync)
            return;

        const bool hasMailbox = m_swapchain->isPresentModeSupported(gpu::PresentMode::Mailbox);
        m_swapchain->setPresentMode(hasMailbox ? gpu::PresentMode::Mailbox : gpu::PresentMode::Immediate);
    }

    void Game::addEmptyPicture()
    {
        auto pass = std::make_unique<graph::RenderGraphPass>();
        pass->name = "Empty picture";
        pass->color = m_renderGraph->getBackbuffer();
        pass->clear = {0.013f, 0.015f, 0.019f, 1.0f};
        m_renderGraph->addPass(std::move(pass));
    }

    void Game::run()
    {
        constexpr double k_minimizedSeconds = 0.5;
        constexpr float k_longestStep = 0.1f;

        platform::FrameLimiter frameLimiter;
        frameLimiter.setMaxFps(static_cast<float>(m_settings.maxFps));

        m_renderer->setEnabled(false);
        m_renderGraph->execute();
        m_window->show();

        auto lastFrame = std::chrono::steady_clock::now();

        while(!m_window->shouldClose())
        {
            uint32_t width{0};
            uint32_t height{0};
            m_window->framebufferSize(width, height);

            if(m_window->isMinimized() || width == 0 || height == 0)
            {
                m_window->waitEvents(k_minimizedSeconds);
                continue;
            }

            m_window->pollEvents();

            const auto now = std::chrono::steady_clock::now();
            const float seconds = std::chrono::duration<float>(now - std::exchange(lastFrame, now)).count();

            update(std::min(seconds, k_longestStep));
            frameLimiter.wait();
        }
    }

    math::Vec3 Game::findViewer()
    {
        const engine::Entity camera = m_scene.getActiveCamera();
        return camera.isValid() ? camera.getWorldPosition() : m_camera.getPosition();
    }

    bool Game::finishLoading()
    {
        if(m_playedWorld->isBusy() || m_models->isLoading() || !m_models->getFarWorld().isComplete())
            return false;

        engine::Pipelines& pipelines = m_renderer->getPipelines();

        if(pipelines.isAutomatic() && !std::exchange(m_isPreparing, true))
        {
            pipelines.prepare(m_scene);

            for(const engine::assets::AssetId material : m_materials.getIds())
                pipelines.prepare(m_assets.findMaterial(material));
        }

        return pipelines.isReady();
    }

    void Game::simulate(float seconds)
    {
        const math::Vec3 viewer = findViewer();
        m_playedWorld->update(viewer);

        if(!m_isLoaded && finishLoading())
        {
            m_isLoaded = true;
            m_simulation.start(m_scene, m_scripts, m_inputMap, m_materials);
        }

        m_isWaiting = m_playedWorld->isWaiting(viewer);

        if(!m_isLoaded || m_isWaiting)
            return;

        m_simulation.update(seconds, m_window->getInput());
        m_window->setCursorMode(m_simulation.wantsMouseLocked() ? platform::CursorMode::Locked : platform::CursorMode::Normal);
        m_isWaiting = m_playedWorld->isWaiting(findViewer());
    }

    void Game::update(float seconds)
    {
        engine::SceneRenderer& sceneRenderer = m_renderer->getSceneRenderer();
        m_models->update(sceneRenderer.getTextureNeeds());
        simulate(seconds);

        if(const gpu::Extent2D size = m_renderGraph->getExtent(m_renderGraph->getBackbuffer()); size.height > 0)
            m_camera.setAspect(static_cast<float>(size.width) / static_cast<float>(size.height));

        m_camera.setExposure(m_renderer->adaptExposure(seconds));
        m_camera.lookThrough(m_scene.getActiveCamera());

        sceneRenderer.setSceneLoading(m_models->isLoading());
        m_renderer->setEnabled(m_isLoaded);
        m_renderer->holdPicture(m_isWaiting);
        m_renderer->update(seconds);
        m_renderGraph->execute();
    }

    bool Game::fail(const std::string& text) const
    {
        platform::showErrorMessage(m_name, text);
        return false;
    }
} //namespace vlx::game
