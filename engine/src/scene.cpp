#include "engine/scene.hpp"

#include "engine/components/camera.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <unordered_set>
#include <utility>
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
        markRestructured(entity);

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
        m_activeCamera = {};
        m_worldSettings = {};
        m_presentCells.clear();
    }

    std::unique_ptr<Scene> Scene::clone() const
    {
        auto copy = std::make_unique<Scene>(m_name);
        copy->m_entities = m_entities;
        copy->m_roots = m_roots;
        copy->m_activeCamera = m_activeCamera;
        copy->m_worldSettings = m_worldSettings;
        copy->m_presentCells = m_presentCells;
        copy->m_touchRound = m_touchRound;

        for(const auto& [type, components] : m_storages)
            copy->m_storages.emplace(type, components->clone());

        return copy;
    }

    void Scene::setWorldSettings(const WorldSettings& settings)
    {
        m_worldSettings.loadDistance = std::clamp(settings.loadDistance, WorldSettings::k_minDistance, WorldSettings::k_maxDistance);
        m_worldSettings.loadEverything = settings.loadEverything;
    }

    const WorldSettings& Scene::getWorldSettings() const
    {
        return m_worldSettings;
    }

    PresentCells& Scene::presentCells()
    {
        return m_presentCells;
    }

    const PresentCells& Scene::getPresentCells() const
    {
        return m_presentCells;
    }

    size_t Scene::getRootCount() const
    {
        return m_roots.size();
    }

    Entity Scene::getRoot(size_t index)
    {
        return index < m_roots.size() ? Entity(this, m_roots[index]) : Entity();
    }

    void Scene::setActiveCamera(Entity camera)
    {
        if(camera.getScene() != this || !camera.get<components::Camera>())
        {
            VLX_ERROR("setActiveCamera() needs an entity of the same scene with a Camera component");
            return;
        }

        m_activeCamera = camera.getId();
    }

    Entity Scene::getActiveCamera()
    {
        if(get<components::Camera>(m_activeCamera))
            return Entity(this, m_activeCamera);

        Entity first;

        each<components::Camera>([&first](Entity entity, components::Camera&)
        {
            if(!first.isValid())
                first = entity;
        });

        return first;
    }

    void Scene::copyComponents(const Scene& scene, EntityId source, EntityId entity)
    {
        for(const auto& [type, components] : scene.m_storages)
        {
            if(components->contains(source))
                components->copyTo(m_storages[type], source, entity);
        }

        transform(entity) = scene.findNode(source)->transform;
        markRestructured(entity);
    }

    void Scene::destroy(std::span<const Entity> entities)
    {
        std::unordered_set<uint32_t> visited;
        std::vector<EntityId> parents;
        bool hasRoots = false;

        for(const Entity& entity : entities)
        {
            if(entity.getScene() != this || !isAlive(entity.getId()))
                continue;

            const EntityId parent = findNode(entity.getId())->parent;
            hasRoots |= !isAlive(parent);

            if(isAlive(parent) && visited.insert(parent.index).second)
                parents.push_back(parent);

            removeTree(entity.getId());
        }

        const auto isGone = [this](EntityId entity) { return !isAlive(entity); };

        if(hasRoots)
            std::erase_if(m_roots, isGone);

        for(const EntityId parent : parents)
        {
            if(Node* node = m_entities.get(parent))
                std::erase_if(node->children, isGone);
        }
    }

    void Scene::destroyEntity(EntityId entity)
    {
        if(!isAlive(entity))
            return;

        detach(entity);
        removeTree(entity);
    }

    void Scene::removeTree(EntityId entity)
    {
        std::vector<EntityId> entities{entity};

        for(size_t i = 0; i < entities.size(); ++i)
        {
            for(const EntityId child : findNode(entities[i])->children)
            {
                if(isAlive(child))
                    entities.push_back(child);
            }
        }

        for(auto it = entities.rbegin(); it != entities.rend(); ++it)
            removeEntity(*it);
    }

    void Scene::removeEntity(EntityId entity)
    {
        for(auto& [type, components] : m_storages)
            components->remove(entity);

        m_entities.remove(entity);
        markRestructured(entity);
    }

    void Scene::markRestructured(EntityId entity)
    {
        ++m_revision;

        if(!m_changes.empty() && m_changes.back().entity == entity)
        {
            m_changes.back().revision = m_revision;
            return;
        }

        m_changes.push_back({entity, m_revision});

        const size_t kept = getEntityCount();

        if(m_changes.size() <= kept * 2)
            return;

        const auto firstKept = m_changes.end() - static_cast<std::ptrdiff_t>(kept);
        m_forgottenRevision = std::prev(firstKept)->revision;
        m_changes.erase(m_changes.begin(), firstKept);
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
        markRestructured(entity);
    }

    bool Scene::isAlive(EntityId entity) const
    {
        return m_entities.get(entity) != nullptr;
    }

    components::Transform& Scene::transform(EntityId entity)
    {
        // Entity::transform() checks isValid() first
        Node& node = *m_entities.get(entity);

        if(m_recordsChanges && node.touchRound != m_touchRound)
        {
            node.touchRound = m_touchRound;
            m_touched.push_back({entity, node.transform});
            m_recordsChanges = m_touched.size() <= getEntityCount();
        }

        return node.transform;
    }

    bool Scene::takeChanges(Changes& changes)
    {
        static_assert(sizeof(components::Transform) == 10 * sizeof(float), "Transform is compared byte by byte, so it must not have gaps");

        const auto restructured = getChangesSince(std::exchange(m_takenRevision, m_revision));
        const bool knowsAll = std::exchange(m_recordsChanges, true) && restructured;
        changes.moved.clear();
        changes.restructured.clear();

        if(knowsAll)
            std::ranges::transform(*restructured, std::back_inserter(changes.restructured), &Change::entity);

        for(const TouchedEntity& touched : m_touched)
        {
            const Node* node = findNode(touched.entity);

            if(node && std::memcmp(&node->transform, &touched.before, sizeof(components::Transform)) != 0)
                changes.moved.push_back(touched.entity);
        }

        m_touched.clear();
        ++m_touchRound;
        return knowsAll;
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

    std::optional<std::span<const Scene::Change>> Scene::getChangesSince(uint64_t revision) const
    {
        if(revision < m_forgottenRevision || revision > m_revision)
            return std::nullopt;

        const std::span changes(std::ranges::upper_bound(m_changes, revision, {}, &Change::revision), m_changes.end());
        return changes.size() <= getEntityCount() ? std::optional(changes) : std::nullopt;
    }
} //namespace vlx::engine
