#ifndef VLX_ENGINE_PROBE_FILL_HPP
#define VLX_ENGINE_PROBE_FILL_HPP

#include "probe_block.hpp"
#include "probe_cache.hpp"
#include "probe_index.hpp"
#include "scene_look.hpp"

#include "vellumix/math/math.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vlx::engine
{
    class ProbeFill
    {
    public:
        struct Place
        {
            ProbeCell cell;
            math::Vec3 position{0.0f};
            uint32_t moves{0};
        };

        void start(const math::Vec3& viewer, std::vector<float> spacings, uint32_t detail, const SceneLook& scene, double time);
        void stop();
        bool isActive() const;

        double makeUseTime();
        double getUseTime() const;

        void take(size_t count, ProbeCache& cache, const ProbeIndex* saved, std::vector<Place>& places);
        void giveBack(std::span<const Place> places);
        void explore(const math::Vec3& position, std::span<const uint32_t> pictures);
        bool startAgain(const ProbeCache& cache, const ProbeIndex* saved);

        bool isWanted(const ProbeCell& cell) const;
        bool hasWork() const;
        uint32_t getFoundCount() const;
        uint32_t getWaitingCount() const;
        uint32_t getUncheckedCount() const;
        std::vector<ProbeCell> findFilled(const ProbeCache& cache, const ProbeIndex* saved) const;
        void addWishes(std::vector<ProbeWish>& wishes) const;

    private:
        struct Candidate
        {
            float distance{0.0f};
            ProbeCell cell;
        };

        using Cells = std::unordered_set<ProbeCell, ProbeCellHash>;

        static bool isFarther(const Candidate& a, const Candidate& b);

        void addStarts(const SceneLook& scene);
        void add(const ProbeCell& cell);
        void wait(const ProbeCell& cell);
        size_t exploreLoaded(size_t count, const ProbeCache& cache, const ProbeIndex* saved);
        std::optional<Place> takeNext();
        Place makePlace(const ProbeCell& cell) const;

        math::Vec3 m_viewer{0.0f};
        std::vector<float> m_spacings;
        std::vector<math::Vec3> m_directions;
        float m_reachInCells{0.0f};
        double m_useTime{0.0};
        bool m_active{false};

        Cells m_surfaces;
        Cells m_wanted;
        std::vector<Candidate> m_waiting;
        std::vector<Place> m_returned;
        std::unordered_map<ProbeBlock, std::vector<ProbeCell>, ProbeBlockHash> m_unloaded;
        size_t m_unloadedCount{0};
        std::vector<ProbeCell> m_starts;
        size_t m_lastMissing{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_FILL_HPP
