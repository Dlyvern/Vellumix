#ifndef VLX_ENGINE_PACK_PACK_MODEL_HPP
#define VLX_ENGINE_PACK_PACK_MODEL_HPP

#include "assets/binary_file.hpp"
#include "material_textures.hpp"

#include "engine/assets/asset_meta.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/assets/texture_import.hpp"

#include "vellumix/gpu/texture_tiling.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <vector>

namespace vlx::engine
{
    struct PackModel
    {
        struct Mesh
        {
            assets::PackedMesh mesh;
            assets::MeshSettings settings;
        };

        struct Texture
        {
            static constexpr uint32_t k_none = std::numeric_limits<uint32_t>::max();

            uint32_t number{k_none};
            bool srgb{false};
            assets::TextureKind kind{assets::TextureKind::Data};
            gpu::TextureTiling tiling{gpu::TextureTiling::Repeat};
            bool alwaysFullSize{false};
            bool combined{false};

            bool operator==(const Texture&) const = default;
        };

        std::vector<Mesh> meshes;
        std::vector<assets::MeshInstance> instances;
        std::vector<MaterialTextures::UsedMaterial> materials;
        std::vector<Texture> textures;

        std::vector<std::byte> write() const;
        static std::optional<PackModel> read(std::span<const std::byte> bytes);

    private:
        static void writeMaterial(assets::BinaryWriter& writer, const MaterialTextures::UsedMaterial& material);
        static MaterialTextures::UsedMaterial readMaterial(assets::BinaryReader& reader);
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PACK_PACK_MODEL_HPP
