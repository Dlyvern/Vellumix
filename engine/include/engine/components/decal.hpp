#ifndef VLX_ENGINE_COMPONENTS_DECAL_HPP
#define VLX_ENGINE_COMPONENTS_DECAL_HPP

#include "engine/assets/asset_reference.hpp"

#include "vellumix/math/math.hpp"

#include <cstdint>

namespace vlx::engine::components
{
    struct Decal
    {
        assets::AssetReference material;
        math::Vec3 size{1.0f, 1.0f, 0.5f};
        int32_t sortOrder{0};
        float fadeAngle{75.0f};
        float softEnds{0.2f};
        float fadeScreenSize{0.01f};

        bool hasMaterial() const { return material != assets::AssetReference{}; }
        math::Mat4 getBox(const math::Mat4& world) const { return math::scale(world, size); }

        bool operator==(const Decal&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_DECAL_HPP
