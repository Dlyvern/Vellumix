#include "engine/script/script_runner.hpp"

#include "engine/components/scripts.hpp"

#include <utility>

namespace vlx::engine::script
{
    void ScriptRunner::start(Scene& scene, const ScriptRegistry& registry, GameInput& input)
    {
        m_input = &input;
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
        if(!script || !entity.isValid() || !m_input)
            return;

        script->m_entity = entity;
        script->m_input = m_input;
        m_slots.push_back({std::move(script)});
    }

    void ScriptRunner::fixedUpdate(float deltaTime)
    {
        startNewScripts();

        for(Slot& slot : m_slots)
        {
            Script& script = *slot.script;

            if(script.needsToBeUpdated && script.m_entity.isValid())
                script.onFixedUpdate(deltaTime);
        }
    }

    void ScriptRunner::update(float deltaTime)
    {
        startNewScripts();

        for(Slot& slot : m_slots)
        {
            Script& script = *slot.script;

            if(script.needsToBeUpdated && script.m_entity.isValid())
                script.onUpdate(deltaTime);
        }
    }

    void ScriptRunner::startNewScripts()
    {
        std::erase_if(m_slots, [](const Slot& slot) { return !slot.script->m_entity.isValid(); });

        for(Slot& slot : m_slots)
        {
            if(slot.started || !slot.script->m_entity.isValid())
                continue;

            slot.started = true;
            slot.script->onStart();
        }
    }
} //namespace vlx::engine::script