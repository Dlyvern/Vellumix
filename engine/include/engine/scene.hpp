#ifndef VLX_ENGINE_SCENE_HPP
#define VLX_ENGINE_SCENE_HPP

#include "entity_id.hpp"
#include "components/transform.hpp"
#include "detail/component_storage.hpp"

#include "vellumix/core/pool.hpp"

#include <memory>
#include <string>
#include <typeindex>
#include <unordered_map>
#include <utility>

namespace vlx::engine
{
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

        template<typename T> T& add(T value = {});
        template<typename T> T* get();
        template<typename T> void remove();

        void destroy();

    private:
        Scene* m_scene{nullptr};
        EntityId m_id;
    };

    class Scene
    {
    public:
        explicit Scene(std::string name);
        ~Scene();
        Scene(const Scene&) = delete;
        Scene& operator=(const Scene&) = delete;

        Entity createEntity();

        std::unique_ptr<Scene> clone() const;

        // fn(Entity, T&). Do not add or remove T inside fn
        template<typename T, typename Fn> void each(Fn&& fn);

        template <typename Fn>
        void eachEntity(Fn&& fn);

        const std::string& getName() const;
        uint32_t getEntityCount() const;

    private:
        // Per-entity access goes through Entity only
        friend class Entity;

        void destroyEntity(EntityId entity);
        bool isAlive(EntityId entity) const;

        components::Transform& transform(EntityId entity);

        template<typename T> T& add(EntityId entity, T value);
        template<typename T> T* get(EntityId entity);
        template<typename T> void remove(EntityId entity);

        template<typename T> detail::ComponentStorage<T>* findStorage();
        template<typename T> detail::ComponentStorage<T>& storage();

        std::string m_name;
        core::Pool<components::Transform, EntityId> m_entities; // every entity has a Transform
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
        if(auto* components = findStorage<T>())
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
        m_entities.forEachWithHandle([this, &fn](EntityId id, components::Transform&)
        {
            fn(Entity(this, id));
        });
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
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_HPP
