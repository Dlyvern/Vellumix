#ifndef VLX_ENGINE_TEXTURE_NEEDS_HPP
#define VLX_ENGINE_TEXTURE_NEEDS_HPP

#include "engine/asset_store.hpp"

#include <cstdint>
#include <limits>
#include <vector>

namespace vlx::engine
{
    struct TextureNeed
    {
        float uvPerPixel{std::numeric_limits<float>::infinity()};
        float distance{std::numeric_limits<float>::infinity()};
        bool isVisible{false};

        bool isNeeded() const;
        void add(const TextureNeed& other);
    };

    class TextureNeeds
    {
    public:
        void add(MaterialId material, const TextureNeed& need);
        void finishRound();

        TextureNeed get(MaterialId material) const;
        uint64_t getRound() const;

    private:
        std::vector<TextureNeed> m_collected;
        std::vector<TextureNeed> m_finished;
        uint64_t m_round{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TEXTURE_NEEDS_HPP
