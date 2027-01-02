#ifndef VLX_EDITOR_DECAL_PLACEMENT_HPP
#define VLX_EDITOR_DECAL_PLACEMENT_HPP

#include "surface_depths.hpp"

#include "engine/components/decal.hpp"
#include "engine/components/transform.hpp"

#include "vellumix/math/math.hpp"

namespace vlx::editor
{
    struct DecalPlacement
    {
        static engine::components::Transform find(const SurfacePoint& surface, const math::Vec3& cameraRight);
        static math::Vec3 findSize(math::Vec2 pictureSize);
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_DECAL_PLACEMENT_HPP
