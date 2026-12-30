#ifndef VLX_UI_FONT_HPP
#define VLX_UI_FONT_HPP

#include "vellumix/math/math.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::ui
{
    struct Glyph
    {
        math::Vec2 offset{0.0f};
        math::Vec2 size{0.0f};
        math::Vec2 uvMin{0.0f};
        math::Vec2 uvMax{0.0f};
        float advance{0.0f};
    };

    class Font
    {
    public:
        static std::unique_ptr<Font> load(const std::filesystem::path& path, float size, float scale = 1.0f, std::string_view characters = {});
        static std::filesystem::path getDefaultPath();
        Font(const Font&) = delete;
        Font& operator=(const Font&) = delete;

        math::Vec2 measure(std::string_view text) const;
        std::string wrap(std::string_view text, float width) const;
        const Glyph& getGlyph(char32_t character) const;

        float getAscent() const;
        float getLineHeight() const;
        float getScale() const;

        uint32_t getAtlasWidth() const;
        uint32_t getAtlasHeight() const;
        const std::vector<uint8_t>& getAtlasPixels() const;
        uint64_t getTextureId() const;

    private:
        Font() = default;

        std::vector<Glyph> m_glyphs;
        std::vector<uint8_t> m_atlas;
        uint32_t m_atlasWidth{0};
        uint32_t m_atlasHeight{0};
        uint64_t m_textureId{0};
        float m_ascent{0.0f};
        float m_lineHeight{0.0f};
        float m_scale{1.0f};
    };
} //namespace vlx::ui

#endif //VLX_UI_FONT_HPP
