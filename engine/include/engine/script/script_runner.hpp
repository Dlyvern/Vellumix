#ifndef VLX_ENGINE_SCRIPT_SCRIPT_RUNNER_HPP
#define VLX_ENGINE_SCRIPT_SCRIPT_RUNNER_HPP

#include "script_registry.hpp"

#include <memory>
#include <vector>

namespace vlx::engine::script
{
    class ScriptRunner
    {
    public:
        void start(Scene& scene, const ScriptRegistry& registry);
        void add(Entity entity, std::unique_ptr<Script> script);
        void update(float deltaTime);
        void stop();

    private:
        struct Slot
        {
            std::unique_ptr<Script> script;
            bool started{false};
        };

        std::vector<Slot> m_slots;
    };
} //namespace vlx::engine::script

#endif //VLX_ENGINE_SCRIPT_SCRIPT_RUNNER_HPP