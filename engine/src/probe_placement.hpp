#ifndef VLX_ENGINE_PROBE_PLACEMENT_HPP
#define VLX_ENGINE_PROBE_PLACEMENT_HPP

#include "vellumix/math/math.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace vlx::engine
{
    class ProbePlacement
    {
    public:
        static constexpr uint32_t k_maxMoves = 4;

        static math::Vec3 getFirstOffset(float spacing);

        std::optional<math::Vec3> findBetterOffset(std::span<const uint32_t> pictures, uint32_t detail, const math::Vec3& offset, float spacing);

    private:
        struct Ray
        {
            math::Vec3 direction{0.0f};
            float share{0.0f};
        };

        void prepareRays(uint32_t detail);
        float readPictures(std::span<const uint32_t> pictures, float maxReach);
        math::Vec3 findNearestSurface(const math::Vec3& place) const;

        std::optional<math::Vec3> leaveWall(const math::Vec3& offset, float spacing) const;
        std::optional<math::Vec3> leaveSurface(const math::Vec3& offset, float spacing) const;

        std::vector<Ray> m_rays;
        std::vector<math::Vec3> m_surfaces;
        std::vector<math::Vec3> m_backSides;
        uint32_t m_detail{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_PLACEMENT_HPP
