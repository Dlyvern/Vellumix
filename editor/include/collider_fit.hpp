#ifndef VLX_EDITOR_COLLIDER_FIT_HPP
#define VLX_EDITOR_COLLIDER_FIT_HPP

#include "engine/asset_store.hpp"
#include "engine/components/physics.hpp"
#include "engine/scene.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <optional>

namespace vlx::editor
{
    class ColliderFit
    {
    public:
        ColliderFit(engine::Entity entity, const engine::AssetStore& assets);

        engine::components::BoxCollider getBox() const;
        engine::components::SphereCollider getSphere() const;
        engine::components::CapsuleCollider getCapsule() const;
        engine::components::Character getCharacter() const;

    private:
        void addMeshes(engine::Entity entity, const engine::AssetStore& assets, const math::Mat4& toRoot);

        std::optional<math::AABB> m_bounds;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_COLLIDER_FIT_HPP
