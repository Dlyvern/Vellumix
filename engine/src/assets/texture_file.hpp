#ifndef VLX_ENGINE_ASSETS_TEXTURE_FILE_HPP
#define VLX_ENGINE_ASSETS_TEXTURE_FILE_HPP

#include "engine/assets/texture_data.hpp"
#include "engine/streaming/stream_queue.hpp"

#include "assets/binary_file.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>

namespace vlx::engine::assets
{
    struct TextureFile
    {
        std::filesystem::path path;
        FileStamp stamp;
        uint64_t offset{0};
        TextureData layout;

        uint32_t findLevel(uint32_t largestSide) const;
        uint64_t getBytes(uint32_t firstLevel) const;
        FilePlace getPlace(uint32_t firstLevel) const;
        std::optional<TextureData> load(uint32_t firstLevel) const;
        std::optional<TextureData> unpack(uint32_t firstLevel, std::span<const std::byte> bytes) const;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_TEXTURE_FILE_HPP
