#include "vellumix/ui/font.hpp"

#include "texture_id.hpp"
#include "utf8.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <fstream>
#include <iterator>

namespace vlx::ui
{
    namespace
    {
        struct Range
        {
            int first{0};
            int count{0};
        };

        constexpr std::array k_ranges{Range{0x20, 95}, Range{0xA0, 224}, Range{0x400, 256}, Range{0x2010, 23}};
        constexpr uint32_t k_minAtlasSide = 256;
        constexpr uint32_t k_maxAtlasSide = 4096;
        constexpr char32_t k_fallbackCharacter = U'?';
    } //namespace

    std::unique_ptr<Font> Font::load(const std::filesystem::path& path, float size, float scale)
    {
        if(size <= 0.0f || scale <= 0.0f)
        {
            VLX_ERROR("Invalid font size {} or scale {}", size, scale);
            return nullptr;
        }

        std::ifstream stream(path, std::ios::binary);
        const std::vector<uint8_t> file{std::istreambuf_iterator<char>(stream), {}};

        stbtt_fontinfo info;

        if(file.empty() || !stbtt_InitFont(&info, file.data(), 0))
        {
            VLX_ERROR("Failed to load font: {}", core::toUtf8(path));
            return nullptr;
        }

        auto font = std::unique_ptr<Font>(new Font());
        font->m_scale = scale;
        font->m_textureId = makeTextureId();

        const float pixelSize = size * scale;

        std::array<std::vector<stbtt_packedchar>, k_ranges.size()> packed;
        std::array<stbtt_pack_range, k_ranges.size()> ranges{};

        for(size_t i = 0; i < k_ranges.size(); ++i)
        {
            packed[i].resize(k_ranges[i].count);
            ranges[i].font_size = STBTT_POINT_SIZE(pixelSize);
            ranges[i].first_unicode_codepoint_in_range = k_ranges[i].first;
            ranges[i].num_chars = k_ranges[i].count;
            ranges[i].chardata_for_range = packed[i].data();
        }

        bool fits = false;

        for(uint32_t side = k_minAtlasSide; side <= k_maxAtlasSide && !fits; side *= 2)
        {
            font->m_atlas.assign(size_t(side) * side, 0);
            font->m_atlasWidth = side;
            font->m_atlasHeight = side;

            stbtt_pack_context context;

            if(!stbtt_PackBegin(&context, font->m_atlas.data(), static_cast<int>(side), static_cast<int>(side), 0, 1, nullptr))
                break;

            fits = stbtt_PackFontRanges(&context, file.data(), 0, ranges.data(), static_cast<int>(ranges.size())) != 0;
            stbtt_PackEnd(&context);
        }

        if(!fits)
        {
            VLX_ERROR("Font {} does not fit into a texture at {} pixels", core::toUtf8(path), pixelSize);
            return nullptr;
        }

        const math::Vec2 atlasSize(font->m_atlasWidth, font->m_atlasHeight);

        const auto makeGlyph = [&](const stbtt_packedchar& source)
        {
            Glyph glyph;
            glyph.offset = math::Vec2(source.xoff, source.yoff) / scale;
            glyph.size = math::Vec2(source.x1 - source.x0, source.y1 - source.y0) / scale;
            glyph.uvMin = math::Vec2(source.x0, source.y0) / atlasSize;
            glyph.uvMax = math::Vec2(source.x1, source.y1) / atlasSize;
            glyph.advance = source.xadvance / scale;
            return glyph;
        };

        Glyph fallback;

        if(stbtt_FindGlyphIndex(&info, k_fallbackCharacter))
            fallback = makeGlyph(packed[0][k_fallbackCharacter - k_ranges[0].first]);

        for(size_t i = 0; i < k_ranges.size(); ++i)
            for(int j = 0; j < k_ranges[i].count; ++j)
                font->m_glyphs.push_back(stbtt_FindGlyphIndex(&info, k_ranges[i].first + j) ? makeGlyph(packed[i][j]) : fallback);

        font->m_glyphs.push_back(fallback);

        int ascent = 0;
        int descent = 0;
        int lineGap = 0;
        stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);

        const float unitScale = stbtt_ScaleForMappingEmToPixels(&info, size);
        font->m_ascent = static_cast<float>(ascent) * unitScale;
        font->m_lineHeight = static_cast<float>(ascent - descent + lineGap) * unitScale;

        return font;
    }

    math::Vec2 Font::measure(std::string_view text) const
    {
        math::Vec2 size(0.0f, m_lineHeight);
        float lineWidth = 0.0f;

        while(!text.empty())
        {
            const char32_t character = takeCharacter(text);

            if(character == U'\n')
            {
                size.y += m_lineHeight;
                lineWidth = 0.0f;
                continue;
            }

            lineWidth += getGlyph(character).advance;
            size.x = std::max(size.x, lineWidth);
        }

        return size;
    }

    const Glyph& Font::getGlyph(char32_t character) const
    {
        size_t rangeStart = 0;

        for(const Range& range : k_ranges)
        {
            const char32_t index = character - static_cast<char32_t>(range.first);

            if(index < static_cast<char32_t>(range.count))
                return m_glyphs[rangeStart + index];

            rangeStart += static_cast<size_t>(range.count);
        }

        return m_glyphs.back();
    }

    float Font::getAscent() const
    {
        return m_ascent;
    }

    float Font::getLineHeight() const
    {
        return m_lineHeight;
    }

    float Font::getScale() const
    {
        return m_scale;
    }

    uint32_t Font::getAtlasWidth() const
    {
        return m_atlasWidth;
    }

    uint32_t Font::getAtlasHeight() const
    {
        return m_atlasHeight;
    }

    const std::vector<uint8_t>& Font::getAtlasPixels() const
    {
        return m_atlas;
    }

    uint64_t Font::getTextureId() const
    {
        return m_textureId;
    }
} //namespace vlx::ui
