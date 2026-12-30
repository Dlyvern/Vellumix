#include "vellumix/ui/font.hpp"

#include "texture_id.hpp"
#include "utf8.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/platform/process.hpp"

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
        constexpr int k_fallbackCharacter = '?';

        std::vector<int> collectCharacters(std::string_view wanted)
        {
            const bool all = wanted.empty();
            std::vector<int> chosen{k_fallbackCharacter};

            while(!wanted.empty())
                chosen.push_back(static_cast<int>(takeCharacter(wanted)));

            std::vector<int> characters;

            for(const Range& range : k_ranges)
                for(int character = range.first; character < range.first + range.count; ++character)
                    if(all || std::ranges::find(chosen, character) != chosen.end())
                        characters.push_back(character);

            return characters;
        }
    } //namespace

    std::filesystem::path Font::getDefaultPath()
    {
        return platform::getExecutableDirectory() / "fonts" / "Roboto-Medium.ttf";
    }

    std::unique_ptr<Font> Font::load(const std::filesystem::path& path, float size, float scale, std::string_view characters)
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

        std::vector<int> packedCharacters = collectCharacters(characters);
        std::vector<stbtt_packedchar> packed(packedCharacters.size());

        stbtt_pack_range packRange{};
        packRange.font_size = STBTT_POINT_SIZE(pixelSize);
        packRange.array_of_unicode_codepoints = packedCharacters.data();
        packRange.num_chars = static_cast<int>(packedCharacters.size());
        packRange.chardata_for_range = packed.data();

        bool fits = false;

        for(uint32_t side = k_minAtlasSide; side <= k_maxAtlasSide && !fits; side *= 2)
        {
            font->m_atlas.assign(size_t(side) * side, 0);
            font->m_atlasWidth = side;
            font->m_atlasHeight = side;

            stbtt_pack_context context;

            if(!stbtt_PackBegin(&context, font->m_atlas.data(), static_cast<int>(side), static_cast<int>(side), 0, 1, nullptr))
                break;

            fits = stbtt_PackFontRanges(&context, file.data(), 0, &packRange, 1) != 0;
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

        const auto findGlyph = [&](int character)
        {
            const auto found = std::ranges::lower_bound(packedCharacters, character);

            if(found == packedCharacters.end() || *found != character || !stbtt_FindGlyphIndex(&info, character))
                return fallback;

            return makeGlyph(packed[static_cast<size_t>(found - packedCharacters.begin())]);
        };

        fallback = findGlyph(k_fallbackCharacter);

        for(const Range& range : k_ranges)
            for(int i = 0; i < range.count; ++i)
                font->m_glyphs.push_back(findGlyph(range.first + i));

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

    std::string Font::wrap(std::string_view text, float width) const
    {
        std::string result;
        std::string line;

        while(!text.empty())
        {
            const size_t end = text.find_first_of(" \n");
            const std::string_view word = text.substr(0, end);
            const char separator = end == std::string_view::npos ? '\0' : text[end];
            text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);

            if(!line.empty() && measure(line + std::string(word)).x > width)
            {
                result += line + '\n';
                line.clear();
            }

            line += word;

            if(separator == '\n')
            {
                result += line + '\n';
                line.clear();
            }
            else if(separator == ' ')
            {
                line += ' ';
            }
        }

        return result + line;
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
