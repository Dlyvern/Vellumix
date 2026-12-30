#include "texture_levels.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace vlx::engine
{
    uint32_t TextureLevels::findLevel(const Texture& texture, const TextureNeed& need)
    {
        if(!need.isNeeded())
            return texture.coarsest;

        const float texelsPerPixel = static_cast<float>(texture.shorterSide) * need.uvPerPixel;

        if(!(texelsPerPixel > 1.0f))
            return texture.finest;

        const float level = std::floor(std::log2(texelsPerPixel));
        return std::clamp(static_cast<uint32_t>(level), texture.finest, texture.coarsest);
    }

    void TextureLevels::setNeed(Texture& texture, const TextureNeed& need, Clock::time_point now)
    {
        constexpr std::chrono::seconds k_keepTime{10};

        texture.needed = findLevel(texture, need);
        texture.kept = std::clamp(texture.kept, texture.finest, texture.coarsest);

        if(need.isVisible)
            texture.lastSeen = now;

        if(texture.needed > texture.kept && now - texture.lastNeeded < k_keepTime)
            return;

        texture.kept = texture.needed;
        texture.lastNeeded = now;
    }

    void TextureLevels::choose(std::span<Texture> textures, uint64_t memoryLimit, Clock::time_point now)
    {
        constexpr uint32_t k_hiddenDrop = 2;

        uint64_t bytes = 0;
        uint32_t mostLevels = 0;

        for(Texture& texture : textures)
        {
            texture.wanted = texture.kept;
            bytes += texture.bytes[texture.wanted];
            mostLevels = std::max(mostLevels, texture.coarsest);
        }

        const auto lower = [&](Texture& texture, uint32_t level)
        {
            level = std::min(level, texture.coarsest);

            if(level <= texture.wanted)
                return;

            bytes -= texture.bytes[texture.wanted] - texture.bytes[level];
            texture.wanted = level;
        };

        for(Texture& texture : textures)
        {
            if(bytes <= memoryLimit)
                return;

            lower(texture, texture.needed);
        }

        for(uint32_t drop = 1; drop <= mostLevels + k_hiddenDrop; ++drop)
        {
            for(Texture& texture : textures)
            {
                if(bytes <= memoryLimit)
                    return;

                if(isHidden(texture, now))
                    lower(texture, texture.needed + drop);
            }

            for(Texture& texture : textures)
            {
                if(bytes <= memoryLimit)
                    return;

                if(drop > k_hiddenDrop && !isHidden(texture, now))
                    lower(texture, texture.needed + drop - k_hiddenDrop);
            }
        }
    }

    uint64_t TextureLevels::getWantedBytes(std::span<const Texture> textures)
    {
        return std::accumulate(textures.begin(), textures.end(), uint64_t{0}, [](uint64_t bytes, const Texture& texture) { return bytes + texture.bytes[texture.wanted]; });
    }

    bool TextureLevels::isHidden(const Texture& texture, Clock::time_point now)
    {
        constexpr std::chrono::seconds k_hiddenAfter{2};

        return now - texture.lastSeen > k_hiddenAfter;
    }
} //namespace vlx::engine
