#include "engine/simulation.hpp"

#include <algorithm>

namespace vlx::engine
{
    void Simulation::start(Scene& scene, const script::ScriptRegistry& registry, InputMap& inputMap)
    {
        m_time = 0.0f;
        m_input.start(inputMap);
        m_physics.start(scene);
        m_scripts.start(scene, registry, m_input);
    }

    void Simulation::stop()
    {
        m_scripts.stop();
        m_physics.stop();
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
        m_scripts.update(frameTime);
    }

    void Simulation::step(const platform::Input& input)
    {
        m_input.beginFrame(input, k_fixedStep, k_fixedStep);
        m_physics.showExact();
        fixedStep();
        m_time = k_fixedStep;
        m_scripts.update(k_fixedStep);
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
    }
} //namespace vlx::engine
