#include "engine/scene.hpp"

#include <algorithm>
#include <iterator>
#include <vector>

namespace vlx::engine
{
    Scene::Scene(std::string name) : m_name(std::move(name))
    {

    }

    Scene::~Scene() = default;

    Entity Scene::createEntity()
    {
        const EntityId entity = m_entities.add(Node{});
        m_roots.push_back(entity);
        ++m_revision;

        return Entity(this, entity);
    }

    void Scene::clear()
    {
        std::vector<EntityId> entities;
        entities.reserve(getEntityCount());

        eachEntity([&entities](Entity entity) { entities.push_back(entity.getId()); });

        for(auto entity = entities.rbegin(); entity != entities.rend(); ++entity)
            removeEntity(*entity);

        m_roots.clear();
    }

    std::unique_ptr<Scene> Scene::clone() const
    {
        auto copy = std::make_unique<Scene>(m_name);
        copy->m_entities = m_entities;
        copy->m_roots = m_roots;

        for(const auto& [type, components] : m_storages)
            copy->m_storages.emplace(type, components->clone());

        return copy;
    }

    void Scene::destroyEntity(EntityId entity)
    {
        if(!isAlive(entity))
            return;

        detach(entity);

        std::vector<EntityId> entities{entity};

        for(size_t i = 0; i < entities.size(); ++i)
        {
            const std::vector<EntityId>& children = findNode(entities[i])->children;
            entities.insert(entities.end(), children.begin(), children.end());
        }

        for(auto it = entities.rbegin(); it != entities.rend(); ++it)
            removeEntity(*it);
    }

    void Scene::removeEntity(EntityId entity)
    {
        for(auto& [type, components] : m_storages)
            components->remove(entity);

        m_entities.remove(entity);
        ++m_revision;
    }

    const Scene::Node* Scene::findNode(EntityId entity) const
    {
        return m_entities.get(entity);
    }

    const std::vector<EntityId>& Scene::getSiblings(EntityId entity) const
    {
        const Node* parent = findNode(findNode(entity)->parent);
        return parent ? parent->children : m_roots;
    }

    void Scene::detach(EntityId entity)
    {
        Node& node = *m_entities.get(entity);
        Node* parent = m_entities.get(node.parent);
        std::vector<EntityId>& siblings = parent ? parent->children : m_roots;

        const auto found = std::find(siblings.rbegin(), siblings.rend(), entity);
        siblings.erase(std::next(found).base());
        node.parent = {};
    }

    void Scene::attach(EntityId entity, EntityId parentId, size_t siblingIndex)
    {
        Node* parent = m_entities.get(parentId);
        std::vector<EntityId>& siblings = parent ? parent->children : m_roots;

        const size_t index = std::min(siblingIndex, siblings.size());
        siblings.insert(siblings.begin() + static_cast<std::ptrdiff_t>(index), entity);
        m_entities.get(entity)->parent = parentId;
        ++m_revision;
    }

    bool Scene::isAlive(EntityId entity) const
    {
        return m_entities.get(entity) != nullptr;
    }

    components::Transform& Scene::transform(EntityId entity)
    {
        // Entity::transform() checks isValid() first
        return m_entities.get(entity)->transform;
    }

    const std::string& Scene::getName() const
    {
        return m_name;
    }

    uint32_t Scene::getEntityCount() const
    {
        return m_entities.getCount();
    }

    uint64_t Scene::getRevision() const
    {
        return m_revision;
    }
} //namespace vlx::engine
