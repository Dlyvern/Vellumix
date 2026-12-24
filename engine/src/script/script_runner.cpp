#include "engine/script/script_runner.hpp"

#include "engine/components/scripts.hpp"

#include <utility>

namespace vlx::engine::script
{
    void ScriptRunner::start(Scene& scene, const ScriptRegistry& registry)
    {
        m_slots.clear();

        scene.each<components::Scripts>([&](Entity entity, components::Scripts& scripts)
        {
            for(const std::string& name : scripts.names)
                add(entity, registry.create(name));
        });
    }

    void ScriptRunner::stop()
    {
        m_slots.clear();
    }

    void ScriptRunner::add(Entity entity, std::unique_ptr<Script> script)
    {
        if(!script || !entity.isValid())
            return;

        script->m_entity = entity;
        m_slots.push_back({std::move(script)});
    }

    void ScriptRunner::update(float deltaTime)
    {
        std::erase_if(m_slots, [](const Slot& slot) { return !slot.script->m_entity.isValid(); });

        for(Slot& slot : m_slots)
        {
            Script& script = *slot.script;

            if(!slot.started && script.m_entity.isValid())
            {
                slot.started = true;
                script.onStart();
            }

            if(script.needsToBeUpdated && script.m_entity.isValid())
                script.onUpdate(deltaTime);
        }
    }

} //namespace vlx::engine::script