#ifndef VLX_ENGINE_PROBE_SETTINGS_HPP
#define VLX_ENGINE_PROBE_SETTINGS_HPP

#include "engine/detail_level.hpp"

#include <cstdint>

namespace vlx::engine
{
    struct ProbeSettings
    {
        bool enabled{true};
        DetailLevel detail{DetailLevel::Normal};
        float areaWidth{32.0f};
        float areaHeight{8.0f};
        bool coarseGrid{true};
        uint32_t looksPerFrame{16};
        bool restWhenStill{true};
        uint32_t relightsPerFrame{1024};
        uint32_t cacheMegabytes{1024};
        bool manyBounces{true};
        bool reflections{true};
        bool showProbes{false};

        bool operator==(const ProbeSettings&) const = default;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_SETTINGS_HPP
