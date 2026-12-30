#include "probe_fill_result.hpp"

namespace vlx::engine
{
    void ProbeFillResult::add(std::span<const ProbeCell> cells)
    {
        for(const ProbeCell& cell : cells)
            places[ProbeBlock::of(cell)].set(ProbeBlock::getIndex(cell));
    }

    uint32_t ProbeFillResult::getPlaceCount() const
    {
        size_t count = 0;

        for(const auto& [block, filled] : places)
            count += filled.count();

        return static_cast<uint32_t>(count);
    }

    uint32_t ProbeFillResult::countMissing(const ProbeIndex& index) const
    {
        size_t count = 0;

        for(const auto& [block, filled] : places)
        {
            const ProbeIndex::Block* saved = index.find(block);
            count += saved ? (filled & ~saved->photos).count() : filled.count();
        }

        return static_cast<uint32_t>(count);
    }
} //namespace vlx::engine
