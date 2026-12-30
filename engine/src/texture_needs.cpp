#include "engine/texture_needs.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace vlx::engine
{
    bool TextureNeed::isNeeded() const
    {
        return std::isfinite(uvPerPixel);
    }

    void TextureNeed::add(const TextureNeed& other)
    {
        uvPerPixel = std::min(uvPerPixel, other.uvPerPixel);
        distance = std::min(distance, other.distance);
        isVisible |= other.isVisible;
    }

    void TextureNeeds::add(MaterialId material, const TextureNeed& need)
    {
        if(material.index >= m_collected.size())
            m_collected.resize(material.index + 1);

        m_collected[material.index].add(need);
    }

    void TextureNeeds::finishRound()
    {
        std::swap(m_collected, m_finished);
        m_collected.clear();
        ++m_round;
    }

    TextureNeed TextureNeeds::get(MaterialId material) const
    {
        return material.index < m_finished.size() ? m_finished[material.index] : TextureNeed{};
    }

    uint64_t TextureNeeds::getRound() const
    {
        return m_round;
    }
} //namespace vlx::engine
