#ifndef VLX_ENGINE_ASSETS_TEXTURE_SOURCE_HPP
#define VLX_ENGINE_ASSETS_TEXTURE_SOURCE_HPP

#include "engine/assets/texture_data.hpp"

#include "assets/texture_file.hpp"

#include "vellumix/gpu/texture_tiling.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace vlx::engine::assets
{
    class AssetDatabase;

    struct TextureSource
    {
        using Channels = std::array<std::filesystem::path, 3>;

        std::filesystem::path path;
        std::optional<Channels> channels;
        std::optional<TextureFile> ready;

        std::vector<std::filesystem::path> getFiles() const;
        uint64_t getFileBytes() const;
        uint32_t findMaximumSize(const AssetDatabase& database) const;
        gpu::TextureTiling findTiling(const AssetDatabase& database) const;
        bool isAlwaysFullSize(const AssetDatabase& database) const;
        bool load(TextureData& out) const;

    private:
        static bool combine(const Channels& channels, TextureData& out);
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_TEXTURE_SOURCE_HPP
