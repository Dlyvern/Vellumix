#ifndef VLX_ENGINE_PROBE_GRIDS_HPP
#define VLX_ENGINE_PROBE_GRIDS_HPP

#include "probe_block.hpp"
#include "probe_cache.hpp"
#include "probe_grid.hpp"
#include "probe_index.hpp"
#include "world_gaps.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <unordered_set>
#include <vector>

namespace vlx::engine
{
    class ProbeGrids
    {
    public:
        static constexpr uint32_t k_maxGrids = 2;

        void clear();
        void reset(const math::IVec3& count, float spacing, bool coarseGrid);
        void setSceneBounds(const std::optional<math::AABB>& bounds);
        void follow(const math::Vec3& viewer, bool exactly);
        void goTo(const math::Vec3& middle);

        void choosePictures(uint32_t lookCount, uint32_t restoreCount, const math::Vec3& position, double time, double freshTime, const ProbeCache& cache, const ProbeIndex* saved,
            std::vector<uint32_t>& looks, std::vector<uint32_t>& restores);
        void chooseRelights(uint32_t count, double time, bool keepSavedLight, std::vector<uint32_t>& probes);
        void addWishes(const math::Vec3& position, std::vector<ProbeWish>& wishes) const;
        void addWishesAhead(const math::Vec3& position, const ProbeIndex& saved, std::vector<ProbeWish>& wishes) const;
        bool isWaitingForFiles() const;

        void markLooked(uint32_t probe, double time);
        void markRestored(uint32_t probe, const math::Vec3& position, double time);
        void markLit(uint32_t probe, double time);
        void markChanged(const math::AABB& area);
        void markPlaced(uint32_t probe);
        void markIncomplete(uint32_t probe);
        void finishIncomplete(const WorldGaps& gaps);
        bool move(uint32_t probe, const math::Vec3& offset);
        float relight(uint32_t probe, double time, float reactionSpeed);

        std::optional<uint32_t> find(const ProbeCell& cell) const;
        bool hasToMove(uint32_t probe) const;
        bool needsPlaceCheck(uint32_t probe) const;
        bool isReady(uint32_t probe) const;
        bool isIncomplete(uint32_t probe) const;
        bool hasSettled(uint32_t probe, double time) const;

        ProbeCell getCell(uint32_t probe) const;
        math::Vec3 getPosition(uint32_t probe) const;
        math::Vec3 getLookPosition(uint32_t probe) const;
        float getSpacing(uint32_t probe) const;

        std::span<const ProbeGrid> getGrids() const;
        const ProbeGrid& getWidest() const;
        uint32_t getProbeCount() const;
        uint32_t getLookedCount() const;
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
        static math::Vec3 moveToScene(const ProbeGrid& grid, const math::Vec3& viewer, const math::AABB& scene);
        static void takeBest(uint32_t count, std::vector<Candidate>& candidates, std::vector<uint32_t>& probes);

        std::vector<ProbeGrid> m_grids{1};
        std::optional<math::AABB> m_sceneBounds;
        std::vector<Candidate> m_candidates;
        std::vector<Candidate> m_cached;
        std::unordered_set<ProbeBlock, ProbeBlockHash> m_neededBlocks;
        bool m_waitsForFiles{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_GRIDS_HPP
