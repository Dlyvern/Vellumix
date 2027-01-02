#ifndef VLX_ENGINE_SPAWN_DECAL_HPP
#define VLX_ENGINE_SPAWN_DECAL_HPP

#include "engine/assets/asset_reference.hpp"
#include "engine/components/decal.hpp"
#include "engine/scene.hpp"

#include "vellumix/math/math.hpp"

namespace vlx::engine
{
    struct NewDecal
    {
        assets::AssetReference material;
        math::Vec3 position{0.0f};
        math::Vec3 normal{0.0f, 1.0f, 0.0f};
        math::Vec3 size{components::Decal{}.size};
        math::Vec3 top{0.0f};
        float turn{0.0f};
        float lifeSpan{0.0f};
        float fadeIn{0.0f};
        float fadeOut{0.0f};
    };

    Entity spawnDecal(Scene& scene, const NewDecal& decal);
    Entity spawnDecalAttached(Entity parent, const NewDecal& decal);

    math::Quat findDecalRotation(const math::Vec3& normal, const math::Vec3& top = math::Vec3(0.0f));
} //namespace vlx::engine

#endif //VLX_ENGINE_SPAWN_DECAL_HPP
