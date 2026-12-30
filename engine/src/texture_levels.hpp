#ifndef VLX_ENGINE_TEXTURE_LEVELS_HPP
#define VLX_ENGINE_TEXTURE_LEVELS_HPP

#include "engine/texture_needs.hpp"

#include <chrono>
#include <cstdint>
#include <span>
#include <vector>

namespace vlx::engine
{
    class TextureLevels
    {
    public:
        using Clock = std::chrono::steady_clock;

        struct Texture
        {
            std::vector<uint64_t> bytes;
            uint32_t shorterSide{0};
            uint32_t finest{0};
            uint32_t coarsest{0};
            uint32_t needed{0};
            uint32_t kept{0};
            uint32_t wanted{0};
            Clock::time_point lastNeeded;
            Clock::time_point lastSeen;
        };

        static uint32_t findLevel(const Texture& texture, const TextureNeed& need);
        static void setNeed(Texture& texture, const TextureNeed& need, Clock::time_point now);
        static void choose(std::span<Texture> textures, uint64_t memoryLimit, Clock::time_point now);
        static uint64_t getWantedBytes(std::span<const Texture> textures);

    private:
        static bool isHidden(const Texture& texture, Clock::time_point now);
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TEXTURE_LEVELS_HPP
