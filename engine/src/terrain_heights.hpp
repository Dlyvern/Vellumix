#ifndef VLX_ENGINE_TERRAIN_HEIGHTS_HPP
#define VLX_ENGINE_TERRAIN_HEIGHTS_HPP

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace vlx::engine
{
    class TerrainHeights
    {
    public:
        static constexpr uint32_t k_largestPiece = 128;
        static constexpr uint32_t k_coarsestStep = 16;

        explicit TerrainHeights(float size);

        uint32_t getPiecesPerSide() const;
        uint32_t getStepsPerPiece() const;
        uint32_t getPointsPerSide() const;
        float getSpacing() const;

        math::Vec2 getPlace(uint32_t column, uint32_t row) const;
        uint32_t findColumn(float x) const;
        float get(uint32_t column, uint32_t row) const;
        void set(uint32_t column, uint32_t row, float height);

        math::Vec3 getPosition(uint32_t column, uint32_t row) const;
        math::Vec3 getNormal(uint32_t column, uint32_t row) const;
        math::AABB getBounds() const;

    private:
        size_t getIndex(uint32_t column, uint32_t row) const;

        float m_size{0.0f};
        uint32_t m_piecesPerSide{1};
        uint32_t m_stepsPerPiece{1};
        float m_spacing{1.0f};
        std::vector<float> m_heights;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_TERRAIN_HEIGHTS_HPP
