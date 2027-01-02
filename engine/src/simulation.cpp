#include "engine/simulation.hpp"

#include "life_spans.hpp"

#include <algorithm>
#include <utility>

namespace vlx::engine
{
    void Simulation::start(Scene& scene, const script::ScriptRegistry& registry, InputMap& inputMap, script::ScriptMaterials materials)
    {
        m_scene = &scene;
        m_time = 0.0f;
        m_input.start(inputMap);
        m_physics.start(scene);
        m_gamePhysics.start(m_physics);
        m_scripts.start(scene, registry, m_input, m_gamePhysics, std::move(materials));
    }

    void Simulation::stop()
    {
        m_scripts.stop();
        m_physics.stop();
        m_scene = nullptr;
    }

    void Simulation::update(float deltaTime, const platform::Input& input)
    {
        const float frameTime = std::min(deltaTime, k_maxFrameTime);
        m_time += frameTime;
        m_input.beginFrame(input, frameTime, k_fixedStep);

        if(m_time >= k_fixedStep)
            m_physics.showExact();

        while(m_time >= k_fixedStep)
        {
            fixedStep();
            m_time -= k_fixedStep;
        }

        m_physics.showBetweenSteps(getStepFraction());
        finishFrame(frameTime);
    }

    void Simulation::step(const platform::Input& input)
    {
        m_input.beginFrame(input, k_fixedStep, k_fixedStep);
        m_physics.showExact();
        fixedStep();
        m_time = k_fixedStep;
        finishFrame(k_fixedStep);
    }

    float Simulation::getStepFraction() const
    {
        return m_time / k_fixedStep;
    }

    bool Simulation::wantsMouseLocked() const
    {
        return m_input.isMouseLocked();
    }

    void Simulation::fixedStep()
    {
        m_input.beginFixedStep();
        m_scripts.fixedUpdate(k_fixedStep);
        m_input.endFixedStep();
        m_physics.step(k_fixedStep);
        m_scripts.tellTouches(m_physics.getTouchChanges());
    }

    void Simulation::finishFrame(float seconds)
    {
        m_scripts.update(seconds);

        if(m_scene)
            advanceLifeSpans(*m_scene, seconds);
    }
} //namespace vlx::engine
