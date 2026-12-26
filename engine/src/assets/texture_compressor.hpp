#ifndef VLX_ENGINE_ASSETS_TEXTURE_COMPRESSOR_HPP
#define VLX_ENGINE_ASSETS_TEXTURE_COMPRESSOR_HPP

#include "engine/assets/texture_data.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace vlx::engine::assets
{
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

        bool operator==(const TextureImport&) const = default;
    };

    class TextureCompressor
    {
    public:
        explicit TextureCompressor(const TextureImport& settings);

        TextureData convert(const TextureData& image) const;

        static gpu::Format getFormat(const TextureImport& settings);
        static std::vector<MipLevel> getMipmaps(gpu::Format format, uint32_t width, uint32_t height);

    private:
        using Pixel = std::array<uint8_t, 4>;
        using AlphaMap = std::array<uint8_t, 256>;

        struct Image
        {
            uint32_t width{0};
            uint32_t height{0};
            std::span<const Pixel> pixels;
        };

        struct ColorTables
        {
            std::array<uint16_t, 256> toLinear;
            std::array<uint8_t, 65536> toSrgb;
        };

        static const ColorTables& getColorTables();

        static Pixel mixData(std::span<const Pixel, 4> pixels);
        static Pixel mixNormal(std::span<const Pixel, 4> pixels);
        static Pixel mixColor(std::span<const Pixel, 4> pixels, bool weighByAlpha);

        std::vector<Pixel> shrink(const Image& image) const;
        void encode(const Image& image, const AlphaMap& alphaMap, std::byte* blocks) const;
        static void copy(const Image& image, const AlphaMap& alphaMap, std::byte* out);

        uint32_t getAlphaLimit() const;
        double getCoverage(const Image& image) const;
        AlphaMap makeAlphaMap(const Image& image, double coverage) const;

        TextureImport m_settings;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_TEXTURE_COMPRESSOR_HPP
