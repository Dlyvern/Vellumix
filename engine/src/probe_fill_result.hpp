#ifndef VLX_ENGINE_PROBE_FILL_RESULT_HPP
#define VLX_ENGINE_PROBE_FILL_RESULT_HPP

#include "probe_block.hpp"
#include "probe_index.hpp"
#include "scene_look.hpp"

#include <cstdint>
#include <span>
#include <unordered_map>

namespace vlx::engine
{
    struct ProbeFillResult
    {
        using Places = std::unordered_map<ProbeBlock, ProbePlaces, ProbeBlockHash>;

        ProbeKind kind;
        SceneLook scene;
        Places places;

        void add(std::span<const ProbeCell> cells);
        uint32_t getPlaceCount() const;
        uint32_t countMissing(const ProbeIndex& index) const;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_FILL_RESULT_HPP
