#ifndef VLX_ENGINE_TRANSLUCENT_DRAW_HPP
#define VLX_ENGINE_TRANSLUCENT_DRAW_HPP

#include "engine/geometry_buffer.hpp"
#include "engine/scene_programs.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/math/aabb.hpp"

#include <cstdint>
#include <tuple>

namespace vlx::engine
{
    struct TranslucentDraw
    {
        const GeometryBuffer* geometry{nullptr};
        gpu::IndexType indexType{gpu::IndexType::Uint32};
        uint32_t firstIndex{0};
        uint32_t indexCount{0};
        uint32_t firstVertex{0};
        uint32_t instance{0};
        uint32_t object{0};
        uint32_t order{0};
        ProgramId program;
        bool mirrored{false};
        bool doubleSided{false};
        bool sways{false};
        bool scatters{false};
        bool bends{false};
        float thickness{0.0f};
        math::AABB bounds;
        float distance{0.0f};
        float centerDistance{0.0f};

        bool isBehind(const TranslucentDraw& other) const
        {
            return std::tie(other.distance, other.centerDistance, object, instance) < std::tie(distance, centerDistance, other.object, other.instance);
        }
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TRANSLUCENT_DRAW_HPP
