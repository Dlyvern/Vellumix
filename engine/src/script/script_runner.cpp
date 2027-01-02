#include "engine/script/script_runner.hpp"

#include "engine/components/scripts.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace vlx::engine::script
{
    void ScriptRunner::start(Scene& scene, const ScriptRegistry& registry, GameInput& input, GamePhysics& physics, ScriptMaterials materials)
    {
        stop();
        m_scene = &scene;
        m_registry = &registry;
        m_input = &input;
        m_physics = &physics;
        m_materials = std::move(materials);
        addNewScripts();
    }

    void ScriptRunner::stop()
    {
        m_slots.clear();
        m_touches.clear();
        m_untold.clear();
        m_knownEntities.clear();
        m_materials = {};
        m_revision = 0;
        m_scene = nullptr;
    }

    void ScriptRunner::add(Entity entity, std::unique_ptr<Script> script)
    {
        if(!script || !entity.isValid() || !m_input)
            return;

        script->m_entity = entity;
        script->m_input = m_input;
        script->m_physics = m_physics;
        script->m_materials = &m_materials;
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

    void ScriptRunner::tellTouches(std::span<const TouchChange> changes)
    {
        if(changes.empty())
            return;

        startNewScripts();

        const auto getListener = [](const TouchChange& change) { return change.listener.getId().index; };
        m_touches.assign(changes.begin(), changes.end());
        std::ranges::stable_sort(m_touches, {}, getListener);

        for(const Slot& slot : m_slots)
        {
            Script& script = *slot.script;

            for(const TouchChange& change : std::ranges::equal_range(m_touches, script.m_entity.getId().index, {}, getListener))
            {
                if(script.m_entity.isValid() && change.listener == script.m_entity)
                    tell(script, change);
            }
        }
    }

    void ScriptRunner::tell(Script& script, const TouchChange& change)
    {
        const Untold untold{&script, change.hit.entity, change.isTrigger};

        if(change.hasEnded)
        {
            if(std::erase(m_untold, untold) > 0)
                return;

            if(change.isTrigger)
                script.onTriggerLeave(change.hit.entity);
            else
                script.onCollisionEnd(change.hit.entity);

            return;
        }

        if(!change.hit.entity.isValid())
        {
            m_untold.push_back(untold);
            return;
        }

        if(change.isTrigger)
        {
            script.onTriggerEnter(change.hit.entity);
            return;
        }

        Collision hit = change.hit;

        if(!hit.part.isValid())
            hit.part = hit.entity;

        script.onCollisionStart(hit);
    }

    void ScriptRunner::addNewScripts()
    {
        if(!m_scene)
            return;

        const uint64_t known = std::exchange(m_revision, m_scene->getRevision());

        if(known == m_revision)
            return;

        const auto changes = m_scene->getChangesSince(known);

        if(!changes)
        {
            m_scene->each<components::Scripts>([this](Entity entity, const components::Scripts&) { addScriptsOf(entity); });
            return;
        }

        for(const Scene::Change& change : *changes)
            addScriptsOf(Entity(m_scene, change.entity));
    }

    void ScriptRunner::addScriptsOf(Entity entity)
    {
        const auto* scripts = entity.get<components::Scripts>();

        if(!scripts)
            return;

        const EntityId id = entity.getId();

        if(id.index >= m_knownEntities.size())
            m_knownEntities.resize(id.index + 1);

        if(std::exchange(m_knownEntities[id.index], id) == id)
            return;

        for(const std::string& name : scripts->names)
            add(entity, m_registry->create(name));
    }

    void ScriptRunner::startNewScripts()
    {
        addNewScripts();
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