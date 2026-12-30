#ifndef VLX_ENGINE_PACK_PACK_TEXTURE_HPP
#define VLX_ENGINE_PACK_PACK_TEXTURE_HPP

#include "assets/texture_file.hpp"

#include "engine/assets/texture_data.hpp"

#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

namespace vlx::engine
{
    class PackFile;

    std::vector<std::byte> writePackTexture(const assets::TextureData& texture);
    std::optional<assets::TextureFile> findPackTexture(const PackFile& pack, std::string_view name);
} //namespace vlx::engine

#endif //VLX_ENGINE_PACK_PACK_TEXTURE_HPP
