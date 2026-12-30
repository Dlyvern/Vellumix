#ifndef VLX_ENGINE_MATERIAL_LOOK_HPP
#define VLX_ENGINE_MATERIAL_LOOK_HPP

#include "mesh_gpu_data.hpp"

#include "engine/assets/material_data.hpp"

#include "vellumix/gpu/texture_tiling.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace vlx::engine
{
    struct MaterialLook
    {
        struct Texture
        {
            uint64_t checksum{0};
            gpu::TextureTiling tiling{gpu::TextureTiling::Repeat};
        };

        struct Box
        {
            math::Vec3 value{0.0f};
            Texture texture;
        };

        static constexpr size_t k_textureCount = 4;

        uint64_t checksum{0};
        std::array<uint32_t, k_textureCount> textureIndices{};

        static MaterialLook make(const MaterialGpuData& data, assets::AlphaMode alphaMode, const std::array<Texture, k_textureCount>& textures);

        void addBoxes(std::string_view setup, std::span<const Box> boxes);
        bool looksLike(const MaterialLook& other) const;
        bool usesSameTextures(const MaterialLook& other) const;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_MATERIAL_LOOK_HPP
