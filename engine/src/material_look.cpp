#include "material_look.hpp"

#include "assets/binary_file.hpp"

#include "vellumix/math/math.hpp"

#include <algorithm>
#include <cstddef>

namespace vlx::engine
{
    MaterialLook MaterialLook::make(const MaterialGpuData& data, assets::AlphaMode alphaMode, const std::array<Texture, k_textureCount>& textures)
    {
        constexpr size_t k_shownWithoutWind = offsetof(MaterialGpuData, flutter);

        MaterialGpuData shown = data;
        shown.baseColorTexture = 0;
        shown.normalTexture = 0;
        shown.ormTexture = 0;
        shown.emissiveTexture = 0;

        const bool isTranslucent = alphaMode == assets::AlphaMode::Translucent;
        const std::array<uint64_t, 6> rest
        {
            textures[0].checksum, textures[1].checksum, textures[2].checksum, textures[3].checksum,
            isTranslucent ? 0 : static_cast<uint64_t>(alphaMode), isTranslucent
        };

        MaterialLook look;
        look.checksum = assets::addToChecksum(assets::addToChecksum(0, &shown, k_shownWithoutWind), rest.data(), sizeof(rest));
        look.textureIndices = {data.baseColorTexture, data.normalTexture, data.ormTexture, data.emissiveTexture};

        const std::array<gpu::TextureTiling, k_textureCount> tilings{textures[0].tiling, textures[1].tiling, textures[2].tiling, textures[3].tiling};
        const bool isOrdinary = data.repeat == math::Vec2(1.0f) && std::ranges::all_of(tilings, [](gpu::TextureTiling tiling) { return tiling == gpu::TextureTiling::Repeat; });

        if(!isOrdinary)
            look.checksum = assets::addToChecksum(assets::addToChecksum(look.checksum, &data.repeat, sizeof(data.repeat)), tilings.data(), sizeof(tilings));

        return look;
    }

    void MaterialLook::addBoxes(std::string_view setup, std::span<const Box> boxes)
    {
        checksum = assets::addToChecksum(checksum, setup.data(), setup.size());

        for(const Box& box : boxes)
        {
            checksum = assets::addToChecksum(checksum, &box.value, sizeof(box.value));
            checksum = assets::addToChecksum(checksum, &box.texture.checksum, sizeof(box.texture.checksum));
            checksum = assets::addToChecksum(checksum, &box.texture.tiling, sizeof(box.texture.tiling));
        }
    }

    bool MaterialLook::looksLike(const MaterialLook& other) const
    {
        return checksum == other.checksum;
    }

    bool MaterialLook::usesSameTextures(const MaterialLook& other) const
    {
        return textureIndices == other.textureIndices;
    }
} //namespace vlx::engine
