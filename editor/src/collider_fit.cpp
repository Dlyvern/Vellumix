#include "collider_fit.hpp"

#include "engine/components/static_mesh.hpp"

#include <algorithm>

namespace vlx::editor
{
    namespace components = engine::components;

    ColliderFit::ColliderFit(engine::Entity entity, const engine::AssetStore& assets)
    {
        if(entity.isValid())
            addMeshes(entity, assets, math::identity());
    }

    void ColliderFit::addMeshes(engine::Entity entity, const engine::AssetStore& assets, const math::Mat4& toRoot)
    {
        const auto* staticMesh = entity.get<components::StaticMesh>();

        if(const engine::Mesh* mesh = staticMesh ? assets.get(staticMesh->mesh) : nullptr)
        {
            const math::AABB bounds = math::transform(mesh->bounds, toRoot);
            m_bounds = m_bounds ? math::merge(*m_bounds, bounds) : bounds;
        }

        entity.eachChild([&](engine::Entity child) { addMeshes(child, assets, toRoot * child.transform().matrix()); });
    }

    components::BoxCollider ColliderFit::getBox() const
    {
        constexpr float k_minSize = 0.01f;

        components::BoxCollider box;

        if(m_bounds)
        {
            box.center = math::center(*m_bounds);
            box.size = math::max(math::extents(*m_bounds) * 2.0f, math::Vec3(k_minSize));
        }

        return box;
    }

    components::SphereCollider ColliderFit::getSphere() const
    {
        components::SphereCollider sphere;

        if(m_bounds)
        {
            const math::Vec3 half = math::extents(*m_bounds);
            sphere.center = math::center(*m_bounds);
            sphere.radius = std::max({half.x, half.y, half.z});
        }

        return sphere;
    }

    components::CapsuleCollider ColliderFit::getCapsule() const
    {
        components::CapsuleCollider capsule;

        if(m_bounds)
        {
            const math::Vec3 half = math::extents(*m_bounds);
            capsule.center = math::center(*m_bounds);
            capsule.radius = std::max(half.x, half.z);
            capsule.height = std::max(half.y, capsule.radius) * 2.0f;
        }

        return capsule;
    }

    components::Character ColliderFit::getCharacter() const
    {
        constexpr float k_minRadius = 0.01f;

        components::Character character;

        if(m_bounds)
        {
            const math::Vec3 half = math::extents(*m_bounds);
            character.center = math::center(*m_bounds);
            character.radius = std::max(std::min(half.x, half.z), k_minRadius);
            character.height = std::max(half.y, character.radius) * 2.0f;
        }

        return character;
    }
} //namespace vlx::editor
