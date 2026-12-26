#ifndef VLX_ENGINE_ASSETS_DDS_LOADER_HPP
#define VLX_ENGINE_ASSETS_DDS_LOADER_HPP

#include "engine/assets/texture_data.hpp"

#include <cstdint>
#include <filesystem>
#include <limits>

namespace vlx::engine::assets
{
    bool loadDds(const std::filesystem::path& path, TextureData& out, uint32_t largestSide = std::numeric_limits<uint32_t>::max());
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_DDS_LOADER_HPP
