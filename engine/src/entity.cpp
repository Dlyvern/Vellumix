#include "engine/entity.hpp"

#include "vellumix/core/log.hpp"

#include <cstdlib>

namespace vlx::engine
{
    Entity::Entity(Scene* scene, EntityId id) : m_scene(scene), m_id(id)
    {

    }

    bool Entity::isValid() const
    {
        return m_scene && m_scene->isAlive(m_id);
    }

    EntityId Entity::getId() const
    {
        return m_id;
    }

    Scene* Entity::getScene() const
    {
        return m_scene;
    }

    components::Transform& Entity::transform()
    {
        // Using a destroyed entity is a bug in the caller, fail loudly instead of corrupting memory
        if(!isValid())
        {
            VLX_ERROR("transform() called on an invalid entity");
            std::abort();
        }

        return m_scene->transform(m_id);
    }

    void Entity::destroy()
    {
        if(m_scene)
            m_scene->destroyEntity(m_id);

        m_scene = nullptr;
        m_id = {};
    }
} //namespace vlx::engine
