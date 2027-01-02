#include "engine/entity.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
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

    const components::Transform& Entity::getTransform() const
    {
        const Scene::Node* node = m_scene ? m_scene->findNode(m_id) : nullptr;

        if(!node)
        {
            VLX_ERROR("getTransform() called on an invalid entity");
            std::abort();
        }

        return node->transform;
    }

    math::Mat4 Entity::getWorldMatrix() const
    {
        const Scene::Node* node = m_scene ? m_scene->findNode(m_id) : nullptr;

        if(!node)
            return math::identity();

        math::Mat4 matrix = node->transform.matrix();

        while((node = m_scene->findNode(node->parent)))
            matrix = node->transform.matrix() * matrix;

        return matrix;
    }

    math::Vec3 Entity::getWorldPosition() const
    {
        return math::Vec3(getWorldMatrix()[3]);
    }

    math::Quat Entity::getWorldRotation() const
    {
        math::Quat rotation = components::Transform{}.rotation;

        for(const Scene::Node* node = m_scene ? m_scene->findNode(m_id) : nullptr; node; node = m_scene->findNode(node->parent))
            rotation = node->transform.rotation * rotation;

        return rotation;
    }

    bool Entity::setParent(Entity parent, size_t siblingIndex)
    {
        if(!isValid())
            return false;

        const bool toRoot = !parent.m_scene;

        if(!toRoot && (parent.m_scene != m_scene || !parent.isValid() || parent.m_id == m_id || parent.isInside(*this)))
            return false;

        const bool changesParent = getParent().m_id != parent.m_id;
        const math::Mat4 world = getWorldMatrix();

        m_scene->detach(m_id);
        m_scene->attach(m_id, parent.m_id, siblingIndex);

        if(!changesParent)
            return true;

        const math::Mat4 parentWorld = parent.getWorldMatrix();

        if(math::determinant(math::Mat3(parentWorld)) != 0.0f)
            transform() = components::Transform::fromMatrix(math::inverse(parentWorld) * world);

        return true;
    }

    Entity Entity::getParent() const
    {
        const Scene::Node* node = m_scene ? m_scene->findNode(m_id) : nullptr;

        return node && node->parent.valid() ? Entity(m_scene, node->parent) : Entity();
    }

    size_t Entity::getSiblingIndex() const
    {
        if(!isValid())
            return 0;

        const std::vector<EntityId>& siblings = m_scene->getSiblings(m_id);
        return static_cast<size_t>(std::find(siblings.begin(), siblings.end(), m_id) - siblings.begin());
    }

    size_t Entity::getChildCount() const
    {
        const Scene::Node* node = m_scene ? m_scene->findNode(m_id) : nullptr;
        return node ? node->children.size() : 0;
    }

    Entity Entity::getChild(size_t index) const
    {
        const Scene::Node* node = m_scene ? m_scene->findNode(m_id) : nullptr;
        return node && index < node->children.size() ? Entity(m_scene, node->children[index]) : Entity();
    }

    bool Entity::isInside(Entity ancestor) const
    {
        for(Entity parent = getParent(); parent.m_scene; parent = parent.getParent())
        {
            if(parent.m_scene == ancestor.m_scene && parent.m_id == ancestor.m_id)
                return true;
        }

        return false;
    }

    void Entity::copyFrom(Entity source)
    {
        if(isValid() && source.isValid())
            m_scene->copyComponents(*source.m_scene, source.m_id, m_id);
    }

    void Entity::destroy()
    {
        if(m_scene)
            m_scene->destroyEntity(m_id);

        m_scene = nullptr;
        m_id = {};
    }
} //namespace vlx::engine
