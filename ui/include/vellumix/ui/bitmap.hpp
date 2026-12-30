#ifndef VLX_UI_BITMAP_HPP
#define VLX_UI_BITMAP_HPP

#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

namespace vlx::ui
{
    //TODO move it from here
    class Bitmap
    {
    public:
        static std::unique_ptr<Bitmap> load(const std::filesystem::path& path);
        static std::unique_ptr<Bitmap> create(uint32_t width, uint32_t height, std::vector<uint8_t> pixels);
        Bitmap(const Bitmap&) = delete;
        Bitmap& operator=(const Bitmap&) = delete;

        uint32_t getWidth() const;
        uint32_t getHeight() const;
        const std::vector<uint8_t>& getPixels() const;
        uint32_t getMipLevels() const;
        std::vector<uint8_t> makeMipmaps() const;
        uint64_t getTextureId() const;

    private:
        Bitmap(uint32_t width, uint32_t height, std::vector<uint8_t> pixels);

        std::vector<uint8_t> m_pixels;
        uint32_t m_width{0};
        uint32_t m_height{0};
        uint64_t m_textureId{0};
    };
} //namespace vlx::ui

#endif //VLX_UI_BITMAP_HPP
