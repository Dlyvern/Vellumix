#include "shader/texture_content.hpp"

#include "engine/assets/texture_data.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/gpu/format.hpp"

#include <algorithm>
#include <array>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    using engine::assets::TextureContent;

    struct KnownWord
    {
        std::string_view text;
        TextureContent content{TextureContent::Color};
    };

    static constexpr std::array k_knownWords
    {
        KnownWord{"normal", TextureContent::Normal},
        KnownWord{"normals", TextureContent::Normal},
        KnownWord{"norm", TextureContent::Normal},
        KnownWord{"nor", TextureContent::Normal},
        KnownWord{"nrm", TextureContent::Normal},
        KnownWord{"n", TextureContent::Normal},

        KnownWord{"color", TextureContent::Color},
        KnownWord{"colour", TextureContent::Color},
        KnownWord{"basecolor", TextureContent::Color},
        KnownWord{"albedo", TextureContent::Color},
        KnownWord{"diffuse", TextureContent::Color},
        KnownWord{"diff", TextureContent::Color},
        KnownWord{"emissive", TextureContent::Color},
        KnownWord{"emission", TextureContent::Color},
        KnownWord{"glow", TextureContent::Color},

        KnownWord{"roughness", TextureContent::Numbers},
        KnownWord{"rough", TextureContent::Numbers},
        KnownWord{"metallic", TextureContent::Numbers},
        KnownWord{"metalness", TextureContent::Numbers},
        KnownWord{"occlusion", TextureContent::Numbers},
        KnownWord{"ao", TextureContent::Numbers},
        KnownWord{"orm", TextureContent::Numbers},
        KnownWord{"arm", TextureContent::Numbers},
        KnownWord{"specular", TextureContent::Numbers},
        KnownWord{"spec", TextureContent::Numbers},
        KnownWord{"gloss", TextureContent::Numbers},
        KnownWord{"smoothness", TextureContent::Numbers},
        KnownWord{"mask", TextureContent::Numbers},
        KnownWord{"opacity", TextureContent::Numbers},
        KnownWord{"height", TextureContent::Numbers},
        KnownWord{"displacement", TextureContent::Numbers},
        KnownWord{"disp", TextureContent::Numbers},
        KnownWord{"bump", TextureContent::Numbers}
    };

    static std::vector<std::string> splitWords(std::string_view name)
    {
        const auto isLower = [](char letter) { return letter >= 'a' && letter <= 'z'; };
        const auto isUpper = [](char letter) { return letter >= 'A' && letter <= 'Z'; };

        std::vector<std::string> words;
        char previous = '\0';

        for(const char letter : name)
        {
            const bool isLetter = isLower(letter) || isUpper(letter);
            const bool followsLetter = isLower(previous) || isUpper(previous);

            if(isLetter && (!followsLetter || (isLower(previous) && isUpper(letter))))
                words.emplace_back();

            if(isLetter)
                words.back() += isUpper(letter) ? static_cast<char>(letter - 'A' + 'a') : letter;

            previous = letter;
        }

        return words;
    }

    TextureContent guessTextureContent(const std::filesystem::path& texture)
    {
        engine::assets::TextureData layout;

        if(engine::assets::loadTextureLayout(texture, layout) && layout.format == gpu::Format::BC5Unorm)
            return TextureContent::Normal;

        const std::vector<std::string> words = splitWords(core::toUtf8(texture.stem()));

        for(const std::string& word : std::views::reverse(words))
        {
            const auto known = std::ranges::find(k_knownWords, word, &KnownWord::text);

            if(known != k_knownWords.end())
                return known->content;
        }

        return TextureContent::Color;
    }
} //namespace vlx::editor
