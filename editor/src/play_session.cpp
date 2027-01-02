#include "play_session.hpp"

#include "vellumix/platform/diagnostics.hpp"

#include <utility>

namespace vlx::editor
{
    PlaySession::PlaySession(engine::World& world, engine::ModelLoader& models, const engine::assets::AssetDatabase& database, engine::FileStreamer& streamer, const engine::script::ScriptRegistry& registry, engine::InputMap& inputMap, engine::Scene& edited) : m_world(world), m_models(models), m_database(database), m_registry(registry), m_inputMap(inputMap), m_edited(edited), m_playedWorld(streamer, models.makePlayedModels())
    {

    }

    void PlaySession::setWorldLoading(const engine::WorldLoadingSettings& settings)
    {
        m_playedWorld.setDistanceShare(settings.getDistanceShare());
        m_playedWorld.setWhenMissing(settings.whenMissing);
    }

    void PlaySession::start(std::vector<engine::PlayedCell> cells, const math::Vec3& freeCamera)
    {
        if(m_copy)
            return;

        m_started = false;
        m_waiting = false;
        m_paused = false;
        m_stepRequested = false;
        platform::Diagnostics::setLine("Play mode", "running");

        m_copy = &m_world.copyScene(m_edited);
        m_models.setOpenScenes({&m_edited, m_copy});
        m_materials = engine::script::ScriptMaterials::find(m_registry, m_database);
        m_models.keepLoaded(m_materials.getIds());
        m_playedWorld.start(*m_copy, std::move(cells), findViewer(freeCamera));
        show(*m_copy);
    }

    void PlaySession::stop()
    {
        if(!m_copy)
            return;

        show(m_edited);

        if(m_started)
            m_simulation.stop();

        m_started = false;
        m_waiting = false;
        m_playedWorld.stop();
        m_models.setOpenScenes({&m_edited});
        m_models.keepLoaded({});
        m_world.destroyScene(*std::exchange(m_copy, nullptr));
        platform::Diagnostics::removeLine("Play mode");
    }

    void PlaySession::togglePause()
    {
        if(!m_copy)
            return;

        m_paused = !m_paused;
        platform::Diagnostics::setLine("Play mode", m_paused ? "paused" : "running");
    }

    void PlaySession::step()
    {
        if(!m_copy)
            return;

        m_paused = true;
        m_stepRequested = true;
        platform::Diagnostics::setLine("Play mode", "paused");
    }

    void PlaySession::update(float deltaTime, const platform::Input& input, const math::Vec3& freeCamera)
    {
        if(!m_copy)
            return;

        const math::Vec3 viewer = findViewer(freeCamera);
        m_playedWorld.update(viewer);
        m_waiting = m_playedWorld.isWaiting(viewer) || (!m_started && m_models.isLoadingKept());

        if(m_waiting)
            return;

        simulate(deltaTime, input);
        m_waiting = m_playedWorld.isWaiting(findViewer(freeCamera));
    }

    PlayState PlaySession::getState() const
    {
        if(!m_copy)
            return PlayState::Stopped;

        return m_paused ? PlayState::Paused : PlayState::Playing;
    }

    bool PlaySession::isPlaying() const
    {
        return m_copy != nullptr;
    }

    bool PlaySession::isWaiting() const
    {
        return m_waiting;
    }

    bool PlaySession::wantsMouseLocked() const
    {
        return m_started && !m_paused && m_simulation.wantsMouseLocked();
    }

    const engine::PlayedWorld& PlaySession::getPlayedWorld() const
    {
        return m_playedWorld;
    }

    math::Vec3 PlaySession::findViewer(const math::Vec3& freeCamera) const
    {
        const engine::Entity camera = m_copy->getActiveCamera();
        return camera.isValid() ? camera.getWorldPosition() : freeCamera;
    }

    void PlaySession::simulate(float deltaTime, const platform::Input& input)
    {
        if(!std::exchange(m_started, true))
            m_simulation.start(*m_copy, m_registry, m_inputMap, m_materials);

        if(std::exchange(m_stepRequested, false))
            m_simulation.step(input);
        else if(!m_paused && deltaTime > 0.0f)
            m_simulation.update(deltaTime, input);
    }

    void PlaySession::show(engine::Scene& scene)
    {
        if(onSceneChanged)
            onSceneChanged(scene);
    }
} //namespace vlx::editor
