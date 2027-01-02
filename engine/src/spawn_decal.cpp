#include "engine/spawn_decal.hpp"

#include "engine/components/life_span.hpp"
#include "engine/components/name.hpp"

#include "vellumix/core/log.hpp"

#include <cmath>

namespace vlx::engine
{
    static constexpr float k_shortest = 1e-4f;

    Entity spawnDecal(Scene& scene, const NewDecal& decal)
    {
        const math::Quat turn = math::angleAxis(math::radians(decal.turn), math::Vec3(0.0f, 0.0f, 1.0f));

        Entity entity = scene.createEntity();
        entity.transform().position = decal.position;
        entity.transform().rotation = math::normalize(findDecalRotation(decal.normal, decal.top) * turn);
        entity.add<components::Name>({"Decal"});
        entity.add<components::Decal>({.material = decal.material, .size = decal.size});

        if(decal.lifeSpan > 0.0f || decal.fadeIn > 0.0f)
            entity.add<components::LifeSpan>({.seconds = decal.lifeSpan, .fadeIn = decal.fadeIn, .fadeOut = decal.fadeOut});

        return entity;
    }

    Entity spawnDecalAttached(Entity parent, const NewDecal& decal)
    {
        if(!parent.isValid())
        {
            VLX_ERROR("spawnDecalAttached() needs an entity that is still there");
            return {};
        }

        Entity entity = spawnDecal(*parent.getScene(), decal);
        entity.setParent(parent);
        return entity;
    }

    math::Quat findDecalRotation(const math::Vec3& normal, const math::Vec3& top)
    {
        constexpr float k_steepestFloor = 0.7071f;

        const math::Vec3 facing = math::length(normal) > k_shortest ? math::normalize(normal) : math::Vec3(0.0f, 1.0f, 0.0f);
        const math::Vec3 usualTop = std::abs(facing.y) > k_steepestFloor ? math::Vec3(0.0f, 0.0f, -1.0f) : math::Vec3(0.0f, 1.0f, 0.0f);
        math::Vec3 up = top - facing * math::dot(top, facing);

        if(math::length(up) <= k_shortest)
            up = usualTop - facing * math::dot(usualTop, facing);

        up = math::normalize(up);
        return math::normalize(math::toQuat(math::Mat3(math::cross(up, facing), up, facing)));
    }
} //namespace vlx::engine
