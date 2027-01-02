#include "terrain_heights.hpp"

#include <algorithm>
#include <cmath>

namespace vlx::engine
{
    TerrainHeights::TerrainHeights(float size) : m_size(size)
    {
        static_assert(k_largestPiece % k_coarsestStep == 0, "The largest piece must be made of whole coarse steps");

        m_piecesPerSide = std::max(static_cast<uint32_t>(std::ceil(size / static_cast<float>(k_largestPiece))), 1u);

        const float pieceSize = size / static_cast<float>(m_piecesPerSide);
        m_stepsPerPiece = std::max(static_cast<uint32_t>(std::ceil(pieceSize / static_cast<float>(k_coarsestStep))), 1u) * k_coarsestStep;
        m_spacing = size / static_cast<float>(m_piecesPerSide * m_stepsPerPiece);
        m_heights.resize(static_cast<size_t>(getPointsPerSide()) * getPointsPerSide(), 0.0f);
    }

    uint32_t TerrainHeights::getPiecesPerSide() const
    {
        return m_piecesPerSide;
    }

    uint32_t TerrainHeights::getStepsPerPiece() const
    {
        return m_stepsPerPiece;
    }

    uint32_t TerrainHeights::getPointsPerSide() const
    {
        return m_piecesPerSide * m_stepsPerPiece + 1;
    }

    float TerrainHeights::getSpacing() const
    {
        return m_spacing;
    }

    math::Vec2 TerrainHeights::getPlace(uint32_t column, uint32_t row) const
    {
        return math::Vec2(static_cast<float>(column), static_cast<float>(row)) * m_spacing - m_size * 0.5f;
    }

    uint32_t TerrainHeights::findColumn(float x) const
    {
        const float column = (x + m_size * 0.5f) / m_spacing;
        return static_cast<uint32_t>(std::clamp(column, 0.0f, static_cast<float>(getPointsPerSide() - 1)));
    }

    float TerrainHeights::get(uint32_t column, uint32_t row) const
    {
        return m_heights[getIndex(column, row)];
    }

    void TerrainHeights::set(uint32_t column, uint32_t row, float height)
    {
        m_heights[getIndex(column, row)] = height;
    }

    math::Vec3 TerrainHeights::getPosition(uint32_t column, uint32_t row) const
    {
        const math::Vec2 place = getPlace(column, row);
        return {place.x, get(column, row), place.y};
    }

    math::Vec3 TerrainHeights::getNormal(uint32_t column, uint32_t row) const
    {
        const uint32_t last = getPointsPerSide() - 1;
        const uint32_t left = column > 0 ? column - 1 : 0;
        const uint32_t right = std::min(column + 1, last);
        const uint32_t back = row > 0 ? row - 1 : 0;
        const uint32_t front = std::min(row + 1, last);

        const float slopeX = (get(right, row) - get(left, row)) / (static_cast<float>(right - left) * m_spacing);
        const float slopeZ = (get(column, front) - get(column, back)) / (static_cast<float>(front - back) * m_spacing);

        return math::normalize(math::Vec3(-slopeX, 1.0f, -slopeZ));
    }

    math::AABB TerrainHeights::getBounds() const
    {
        const auto [lowest, highest] = std::ranges::minmax_element(m_heights);
        const uint32_t last = getPointsPerSide() - 1;
        const math::Vec2 first = getPlace(0, 0);
        const math::Vec2 end = getPlace(last, last);

        return {{first.x, *lowest, first.y}, {end.x, *highest, end.y}};
    }

    size_t TerrainHeights::getIndex(uint32_t column, uint32_t row) const
    {
        return static_cast<size_t>(row) * getPointsPerSide() + column;
    }
} //namespace vlx::engine
