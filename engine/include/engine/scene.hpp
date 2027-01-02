#ifndef VLX_ENGINE_SCENE_HPP
#define VLX_ENGINE_SCENE_HPP

#include "entity_id.hpp"
#include "components/transform.hpp"
#include "detail/component_storage.hpp"
#include "present_cells.hpp"
#include "world_settings.hpp"

#include "vellumix/core/pool.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vlx::engine
{
    class RenderScene;
    class Scene;

    // Cheap handle to an entity, copy it freely. The data lives in the Scene
    class Entity
    {
    public:
        Entity() = default;
        Entity(Scene* scene, EntityId id);

        bool isValid() const; // scene set and entity alive
        EntityId getId() const;
        Scene* getScene() const;

        components::Transform& transform();
        const components::Transform& getTransform() const;

        math::Mat4 getWorldMatrix() const;
        math::Vec3 getWorldPosition() const;
        math::Quat getWorldRotation() const;

        bool setParent(Entity parent, size_t siblingIndex = SIZE_MAX);
        Entity getParent() const;
        size_t getSiblingIndex() const;
        size_t getChildCount() const;
        Entity getChild(size_t index) const;
        bool isInside(Entity ancestor) const;

        template<typename Fn> void eachChild(Fn&& fn) const;

        template<typename T> T& add(T value = {});
        template<typename T> T* get();
        template<typename T> void remove();

        void copyFrom(Entity source);
        void destroy();

        bool operator==(const Entity&) const = default;

    private:
        Scene* m_scene{nullptr};
        EntityId m_id;
    };

    class Scene
    {
    public:
        struct Change
        {
            EntityId entity;
            uint64_t revision{0};
        };

        explicit Scene(std::string name);
        ~Scene();
        Scene(const Scene&) = delete;
        Scene& operator=(const Scene&) = delete;

        Entity createEntity();
        void destroy(std::span<const Entity> entities);
        void clear();

        std::unique_ptr<Scene> clone() const;

        void setWorldSettings(const WorldSettings& settings);
        const WorldSettings& getWorldSettings() const;

        PresentCells& presentCells();
        const PresentCells& getPresentCells() const;

        // fn(Entity, T&). Do not add or remove T inside fn
        template<typename T, typename Fn> void each(Fn&& fn);

        template <typename Fn>
        void eachEntity(Fn&& fn);

        template<typename Fn> void eachRoot(Fn&& fn);
        size_t getRootCount() const;
        Entity getRoot(size_t index);

        void setActiveCamera(Entity camera);
        Entity getActiveCamera();

        const std::string& getName() const;
        uint32_t getEntityCount() const;
        uint64_t getRevision() const;
        std::optional<std::span<const Change>> getChangesSince(uint64_t revision) const;

    private:
        // Per-entity access goes through Entity only
        friend class Entity;
        friend class RenderScene;

        struct Node
        {
            components::Transform transform;
            EntityId parent;
            std::vector<EntityId> children;
            uint64_t touchRound{0};
        };

        struct TouchedEntity
        {
            EntityId entity;
            components::Transform before;
        };

        struct Changes
        {
            std::vector<EntityId> moved;
            std::vector<EntityId> restructured;
        };

        bool takeChanges(Changes& changes);
        void markRestructured(EntityId entity);

        void copyComponents(const Scene& scene, EntityId source, EntityId entity);
        void destroyEntity(EntityId entity);
        void removeTree(EntityId entity);
        void removeEntity(EntityId entity);
        bool isAlive(EntityId entity) const;

        const Node* findNode(EntityId entity) const;
        const std::vector<EntityId>& getSiblings(EntityId entity) const;
        void detach(EntityId entity);
        void attach(EntityId entity, EntityId parent, size_t siblingIndex);

        components::Transform& transform(EntityId entity);

        template<typename T> T& add(EntityId entity, T value);
        template<typename T> T* get(EntityId entity);
        template<typename T> void remove(EntityId entity);

        template<typename T> detail::ComponentStorage<T>* findStorage();
        template<typename T> detail::ComponentStorage<T>& storage();

        std::string m_name;
        core::Pool<Node, EntityId> m_entities; // every entity has a Transform
        std::vector<EntityId> m_roots;
        EntityId m_activeCamera;
        WorldSettings m_worldSettings;
        PresentCells m_presentCells;
        uint64_t m_revision{1};
        std::vector<Change> m_changes;
        uint64_t m_forgottenRevision{1};
        uint64_t m_takenRevision{0};
        std::vector<TouchedEntity> m_touched;
        uint64_t m_touchRound{1};
        bool m_recordsChanges{false};
        std::unordered_map<std::type_index, std::unique_ptr<detail::IComponentStorage>> m_storages;
    };

    template<typename T>
    detail::ComponentStorage<T>* Scene::findStorage()
    {
        auto it = m_storages.find(std::type_index(typeid(T)));

        if(it == m_storages.end())
            return nullptr;

        return static_cast<detail::ComponentStorage<T>*>(it->second.get());
    }

    template<typename T>
    detail::ComponentStorage<T>& Scene::storage()
    {
        if(auto* existing = findStorage<T>())
            return *existing;

        auto created = std::make_unique<detail::ComponentStorage<T>>();
        auto& result = *created;
        m_storages.emplace(std::type_index(typeid(T)), std::move(created));

        return result;
    }

    template<typename T>
    T& Scene::add(EntityId entity, T value)
    {
        markRestructured(entity);
        return storage<T>().add(entity, std::move(value));
    }

    template<typename T>
    T* Scene::get(EntityId entity)
    {
        auto* components = findStorage<T>();

        return components ? components->get(entity) : nullptr;
    }

    template<typename T>
    void Scene::remove(EntityId entity)
    {
        auto* components = findStorage<T>();

        if(!components || !components->get(entity))
            return;

        markRestructured(entity);
        components->remove(entity);
    }

    template<typename T, typename Fn>
    void Scene::each(Fn&& fn)
    {
        auto* components = findStorage<T>();

        if(!components)
            return;

        components->each([this, &fn](EntityId id, T& component)
        {
            fn(Entity(this, id), component);
        });
    }

    template <typename Fn>
    void Scene::eachEntity(Fn&& fn)
    {
        m_entities.forEachWithHandle([this, &fn](EntityId id, Node&)
        {
            fn(Entity(this, id));
        });
    }

    template<typename Fn>
    void Scene::eachRoot(Fn&& fn)
    {
        for(const EntityId id : m_roots)
            fn(Entity(this, id));
    }

    // Entity templates, here because they need the full Scene

    template<typename T>
    T& Entity::add(T value)
    {
        return m_scene->add<T>(m_id, std::move(value));
    }

    template<typename T>
    T* Entity::get()
    {
        return m_scene ? m_scene->get<T>(m_id) : nullptr;
    }

    template<typename T>
    void Entity::remove()
    {
        if(m_scene)
            m_scene->remove<T>(m_id);
    }

    template<typename Fn>
    void Entity::eachChild(Fn&& fn) const
    {
        const Scene::Node* node = m_scene ? m_scene->findNode(m_id) : nullptr;

        if(!node)
            return;

        for(const EntityId id : node->children)
            fn(Entity(m_scene, id));
    }
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_HPP
