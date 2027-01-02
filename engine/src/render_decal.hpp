#ifndef VLX_ENGINE_RENDER_DECAL_HPP
#define VLX_ENGINE_RENDER_DECAL_HPP

#include "engine/asset_store.hpp"
#include "engine/scene_programs.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <optional>

namespace vlx::engine
{
    struct RenderDecal
    {
        math::Mat4 box{1.0f};
        math::AABB bounds;
        int32_t sortOrder{0};
        uint32_t materialIndex{0};
        MaterialId material;
        ProgramId program;
        float fadeAngle{180.0f};
        float softEnds{0.0f};
        float fadeScreenSize{0.0f};
        float strength{1.0f};
        std::optional<float> age;
        uint32_t entity{0};

        float getWidth() const;
        float getStrength(const math::Mat4& projection, const math::Vec3& cameraPosition) const;
        math::Vec2 getAngleFade() const;
        bool isBelow(const RenderDecal& other) const;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_RENDER_DECAL_HPP
