#ifndef VLX_ENGINE_PROBE_CACHE_HPP
#define VLX_ENGINE_PROBE_CACHE_HPP

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    struct ProbeCell
    {
        uint32_t grid{0};
        math::IVec3 cell{0};

        bool operator==(const ProbeCell&) const = default;
    };

    class ProbeCache
    {
    public:
        struct Pictures
        {
            ProbeCell cell;
            math::Vec3 position{0.0f};
            double lookTime{0.0};
            double useTime{0.0};
            std::vector<uint32_t> words;
        };

        void setLimit(uint64_t bytes);
        void clear();

        void store(const ProbeCell& cell, const math::Vec3& position, double lookTime, std::span<const uint32_t> words);
        const Pictures* use(const ProbeCell& cell, double time);
        bool contains(const ProbeCell& cell) const;
        void forget(const math::AABB& area);

        uint32_t getCount() const;
        uint64_t getMemoryBytes() const;

    private:
        struct CellHash
        {
            size_t operator()(const ProbeCell& cell) const;
        };

        void makeRoom();

        template<typename Predicate>
        void removeIf(Predicate&& predicate);

        std::vector<Pictures> m_entries;
        std::unordered_map<ProbeCell, uint32_t, CellHash> m_indices;
        std::vector<double> m_useTimes;
        uint64_t m_memoryBytes{0};
        uint64_t m_limit{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_CACHE_HPP
