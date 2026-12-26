#ifndef VLX_ENGINE_SIMULATION_HPP
#define VLX_ENGINE_SIMULATION_HPP

#include "engine/input/game_input.hpp"
#include "engine/physics_runner.hpp"
#include "engine/scene.hpp"
#include "engine/script/script_registry.hpp"
#include "engine/script/script_runner.hpp"

namespace vlx::engine
{
    class Simulation
    {
    public:
        static constexpr float k_fixedStep = 1.0f / 60.0f;
        static constexpr float k_maxFrameTime = 0.1f;

        Simulation() = default;
        Simulation(const Simulation&) = delete;
        Simulation& operator=(const Simulation&) = delete;

        void start(Scene& scene, const script::ScriptRegistry& registry, InputMap& inputMap);
        void stop();
        void update(float deltaTime, const platform::Input& input);
        void step(const platform::Input& input);

        float getStepFraction() const;
        bool wantsMouseLocked() const;

    private:
        void fixedStep();

        GameInput m_input;
        script::ScriptRunner m_scripts;
        PhysicsRunner m_physics;
        float m_time{0.0f};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SIMULATION_HPP
