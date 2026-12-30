#ifndef VLX_ENGINE_ASSETS_DDS_LOADER_HPP
#define VLX_ENGINE_ASSETS_DDS_LOADER_HPP

#include "assets/texture_file.hpp"

#include "engine/assets/texture_data.hpp"

#include <cstdint>
#include <filesystem>
#include <optional>

namespace vlx::engine::assets
{
    bool isDds(const std::filesystem::path& path);
    bool loadDds(const std::filesystem::path& path, TextureData& out, uint32_t largestSide = k_fullSize);
    bool loadDdsLayout(const std::filesystem::path& path, TextureData& out);
    std::optional<TextureFile> findDds(const std::filesystem::path& path);
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_DDS_LOADER_HPP
