#include "play_session.hpp"

#include "vellumix/platform/diagnostics.hpp"

#include <utility>

namespace vlx::editor
{
    PlaySession::PlaySession(engine::World& world, engine::ModelLoader& models, const engine::script::ScriptRegistry& registry, engine::InputMap& inputMap, engine::Scene& edited) : m_world(world), m_models(models), m_registry(registry), m_inputMap(inputMap), m_edited(edited)
    {

    }

    void PlaySession::start()
    {
        if(m_copy)
            return;

        m_paused = false;
        m_stepRequested = false;
        platform::Diagnostics::setLine("Play mode", "running");

        m_copy = &m_world.copyScene(m_edited);
        m_models.setOpenScenes({&m_edited, m_copy});
        show(*m_copy);
        m_simulation.start(*m_copy, m_registry, m_inputMap);
    }

    void PlaySession::stop()
    {
        if(!m_copy)
            return;

        show(m_edited);
        m_simulation.stop();
        m_models.setOpenScenes({&m_edited});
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

    void PlaySession::update(float deltaTime, const platform::Input& input)
    {
        if(!m_copy)
            return;

        if(std::exchange(m_stepRequested, false))
            m_simulation.step(input);
        else if(!m_paused)
            m_simulation.update(deltaTime, input);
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

    bool PlaySession::wantsMouseLocked() const
    {
        return m_copy && !m_paused && m_simulation.wantsMouseLocked();
    }

    void PlaySession::show(engine::Scene& scene)
    {
        if(onSceneChanged)
            onSceneChanged(scene);
    }
} //namespace vlx::editor
