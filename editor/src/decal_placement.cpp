#include "decal_placement.hpp"

#include "engine/spawn_decal.hpp"

#include <cmath>

namespace vlx::editor
{
    static math::Vec3 straighten(const math::Vec3& normal)
    {
        constexpr float k_nearlyStraight = 0.9998f;

        for(const int axis : {0, 1, 2})
        {
            if(std::abs(normal[axis]) < k_nearlyStraight)
                continue;

            math::Vec3 straight(0.0f);
            straight[axis] = normal[axis] > 0.0f ? 1.0f : -1.0f;
            return straight;
        }

        return normal;
    }

    engine::components::Transform DecalPlacement::find(const SurfacePoint& surface, const math::Vec3& cameraRight)
    {
        constexpr float k_steepestFloor = 0.7071f;

        const math::Vec3 facing = straighten(surface.normal);
        const bool isFloorOrCeiling = std::abs(facing.y) > k_steepestFloor;

        engine::components::Transform transform;
        transform.position = surface.position;
        transform.rotation = engine::findDecalRotation(facing, isFloorOrCeiling ? math::cross(facing, cameraRight) : math::Vec3(0.0f, 1.0f, 0.0f));
        return transform;
    }

    math::Vec3 DecalPlacement::findSize(math::Vec2 pictureSize)
    {
        math::Vec3 size = engine::components::Decal{}.size;

        if(pictureSize.x > 0.0f && pictureSize.y > 0.0f)
            size.y = size.x * pictureSize.y / pictureSize.x;

        return size;
    }
} //namespace vlx::editor
