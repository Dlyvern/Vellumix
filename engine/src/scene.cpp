#include "engine/scene.hpp"

namespace vlx::engine
{
    Scene::Scene(std::string name) : m_name(std::move(name))
    {

    }

    Scene::~Scene() = default;

    Entity Scene::createEntity()
    {
        return Entity(this, m_entities.add(components::Transform{}));
    }

    std::unique_ptr<Scene> Scene::clone() const
    {
        auto copy = std::make_unique<Scene>(m_name);
        copy->m_entities = m_entities;

        for(const auto& [type, components] : m_storages)
            copy->m_storages.emplace(type, components->clone());

        return copy;
    }

    void Scene::destroyEntity(EntityId entity)
    {
        if(!isAlive(entity))
            return;

        for(auto& [type, components] : m_storages)
            components->remove(entity);

        m_entities.remove(entity);
    }

    bool Scene::isAlive(EntityId entity) const
    {
        return m_entities.get(entity) != nullptr;
    }

    components::Transform& Scene::transform(EntityId entity)
    {
        // Entity::transform() checks isValid() first
        return *m_entities.get(entity);
    }

    const std::string& Scene::getName() const
    {
        return m_name;
    }

    uint32_t Scene::getEntityCount() const
    {
        return m_entities.getCount();
    }
} //namespace vlx::engine
