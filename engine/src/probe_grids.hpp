#ifndef VLX_ENGINE_PROBE_GRIDS_HPP
#define VLX_ENGINE_PROBE_GRIDS_HPP

#include "probe_cache.hpp"
#include "probe_grid.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace vlx::engine
{
    class ProbeGrids
    {
    public:
        static constexpr uint32_t k_maxGrids = 2;

        void clear();
        void reset(const math::IVec3& count, float spacing, bool coarseGrid);
        void follow(const math::Vec3& position);

        void choosePictures(uint32_t lookCount, uint32_t restoreCount, const math::Vec3& position, double time, double freshTime, const ProbeCache& cache,
            std::vector<uint32_t>& looks, std::vector<uint32_t>& restores);
        void chooseRelights(uint32_t count, double time, std::vector<uint32_t>& probes);

        void markLooked(uint32_t probe, double time);
        void markChanged(const math::AABB& area);
        float relight(uint32_t probe, double time, float reactionSpeed);

        ProbeCell getCell(uint32_t probe) const;
        math::Vec3 getPosition(uint32_t probe) const;
        float getSpacing(uint32_t probe) const;
        float getFade(uint32_t probe, double time) const;

        std::span<const ProbeGrid> getGrids() const;
        const ProbeGrid& getWidest() const;
        uint32_t getProbeCount() const;
        uint32_t getReadyCount() const;

    private:
        struct Candidate
        {
            double priority{0.0};
            uint32_t probe{0};
        };

        struct Place
        {
            uint32_t grid{0};
            uint32_t slot{0};
        };

        Place find(uint32_t probe) const;
        static void takeBest(uint32_t count, std::vector<Candidate>& candidates, std::vector<uint32_t>& probes);

        std::vector<ProbeGrid> m_grids{1};
        std::vector<Candidate> m_candidates;
        std::vector<Candidate> m_cached;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_GRIDS_HPP
