#include "probe_placement.hpp"

#include "probe_photo.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace vlx::engine
{
    namespace
    {
        constexpr float k_firstOffset = 0.1f;
        constexpr float k_maxOffset = 0.45f;
    } //namespace

    math::Vec3 ProbePlacement::getFirstOffset(float spacing)
    {
        return math::Vec3(k_firstOffset * spacing);
    }

    std::optional<math::Vec3> ProbePlacement::findBetterOffset(std::span<const uint32_t> pictures, uint32_t detail, const math::Vec3& offset, float spacing)
    {
        constexpr float k_surfaceReach = 1.6f;
        constexpr float k_insideWallShare = 0.25f;

        prepareRays(detail);

        const float backShare = readPictures(pictures, k_surfaceReach * spacing);

        return backShare > k_insideWallShare ? leaveWall(offset, spacing) : leaveSurface(offset, spacing);
    }

    void ProbePlacement::prepareRays(uint32_t detail)
    {
        if(m_detail == detail)
            return;

        m_detail = detail;
        m_rays.clear();

        float everything = 0.0f;

        for(const math::Vec3& direction : ProbePhoto::makeDirections(detail))
        {
            const float towardsFace = std::max({std::abs(direction.x), std::abs(direction.y), std::abs(direction.z)});

            Ray& ray = m_rays.emplace_back();
            ray.direction = direction;
            ray.share = towardsFace * towardsFace * towardsFace;
            everything += ray.share;
        }

        for(Ray& ray : m_rays)
            ray.share /= everything;
    }

    float ProbePlacement::readPictures(std::span<const uint32_t> pictures, float maxReach)
    {
        m_surfaces.clear();
        m_backSides.clear();

        const ProbePhoto photo(pictures, m_rays.size());
        float backShare = 0.0f;

        for(size_t i = 0; i < m_rays.size(); ++i)
        {
            const float reach = photo.getDistance(i);

            if(reach < 0.0f)
                backShare += m_rays[i].share;

            if(std::abs(reach) > maxReach)
                continue;

            m_surfaces.push_back(m_rays[i].direction * std::abs(reach));

            if(reach < 0.0f)
                m_backSides.push_back(m_surfaces.back());
        }

        return backShare;
    }

    math::Vec3 ProbePlacement::findNearestSurface(const math::Vec3& place) const
    {
        math::Vec3 nearest(std::numeric_limits<float>::max());
        float nearestSquared = std::numeric_limits<float>::max();

        for(const math::Vec3& surface : m_surfaces)
        {
            const math::Vec3 way = surface - place;
            const float distanceSquared = math::dot(way, way);

            if(distanceSquared >= nearestSquared)
                continue;

            nearest = surface;
            nearestSquared = distanceSquared;
        }

        return nearest;
    }

    std::optional<math::Vec3> ProbePlacement::leaveWall(const math::Vec3& offset, float spacing) const
    {
        constexpr float k_wantedMargin = 0.15f;
        constexpr float k_leastMargin = 0.05f;
        constexpr float k_smallestDirection = 1e-6f;

        const float limit = k_maxOffset * spacing;
        std::optional<math::Vec3> best;
        float bestReach = std::numeric_limits<float>::max();

        for(const math::Vec3& backSide : m_backSides)
        {
            const float reach = math::length(backSide);

            if(reach <= 0.0f || reach >= bestReach)
                continue;

            const math::Vec3 direction = backSide / reach;
            float room = std::numeric_limits<float>::max();

            for(int axis = 0; axis < 3; ++axis)
            {
                if(std::abs(direction[axis]) > k_smallestDirection)
                    room = std::min(room, (std::copysign(limit, direction[axis]) - offset[axis]) / direction[axis]);
            }

            if(room < reach + k_leastMargin * spacing)
                continue;

            best = offset + direction * std::min(reach + k_wantedMargin * spacing, room);
            bestReach = reach;
        }

        return best;
    }

    std::optional<math::Vec3> ProbePlacement::leaveSurface(const math::Vec3& offset, float spacing) const
    {
        constexpr float k_wantedClearance = 0.3f;
        constexpr float k_enoughClearance = 0.24f;
        constexpr float k_smallestMove = 0.05f;
        constexpr uint32_t k_steps = 16;

        if(m_surfaces.empty())
            return std::nullopt;

        const float wanted = k_wantedClearance * spacing;
        const math::Vec3 limit(k_maxOffset * spacing);

        math::Vec3 place(0.0f);
        math::Vec3 nearest = findNearestSurface(place);
        float clearance = math::length(nearest - place);

        if(clearance >= k_enoughClearance * spacing)
            return std::nullopt;

        math::Vec3 best = place;
        float bestClearance = clearance;

        for(uint32_t step = 0; step < k_steps && clearance > 0.0f && clearance < wanted; ++step)
        {
            const float distance = std::min(wanted - clearance, clearance) * 0.5f;
            const math::Vec3 moved = offset + place + (place - nearest) / clearance * distance;

            place = math::min(math::max(moved, -limit), limit) - offset;
            nearest = findNearestSurface(place);
            clearance = math::length(nearest - place);

            if(clearance <= bestClearance)
                continue;

            best = place;
            bestClearance = clearance;
        }

        if(math::length(best) < k_smallestMove * spacing)
            return std::nullopt;

        return offset + best;
    }
} //namespace vlx::engine
