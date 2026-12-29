#ifndef VLX_ENGINE_ASSETS_DDS_LOADER_HPP
#define VLX_ENGINE_ASSETS_DDS_LOADER_HPP

#include "engine/assets/texture_data.hpp"

#include <cstdint>
#include <filesystem>

namespace vlx::engine::assets
{
    bool loadDds(const std::filesystem::path& path, TextureData& out, uint32_t largestSide = k_fullSize);
    bool loadDdsLayout(const std::filesystem::path& path, TextureData& out);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_DDS_LOADER_HPP
