#ifndef VLX_ENGINE_ASSETS_TEXTURE_IMPORT_HPP
#define VLX_ENGINE_ASSETS_TEXTURE_IMPORT_HPP

#include "engine/assets/texture_data.hpp"

#include <cstdint>
#include <filesystem>
#include <vector>

namespace vlx::engine::assets
{
    class AssetDatabase;

    enum class TextureKind : uint8_t
    {
        Normal,
        Data,
        Color,
        Cutout
    };

    struct TextureImport
    {
        TextureKind kind{TextureKind::Data};
        float alphaCutoff{0.0f};
        bool compressed{true};
        bool flipGreen{false};
        uint32_t maximumSize{k_fullSize};

        bool operator==(const TextureImport&) const = default;
    };

    class TextureImporter
    {
    public:
        explicit TextureImporter(const AssetDatabase& database);

        bool load(const std::filesystem::path& texture, const TextureImport& settings, TextureData& out) const;

        static TextureKind guessKind(const std::filesystem::path& texture);
        static std::vector<MipLevel> getMipmaps(const TextureImport& settings, uint32_t width, uint32_t height);

    private:
        std::filesystem::path m_cacheDirectory;
        std::filesystem::path m_assetsDirectory;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_TEXTURE_IMPORT_HPP
