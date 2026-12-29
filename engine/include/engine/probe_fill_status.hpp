#ifndef VLX_ENGINE_PROBE_FILL_STATUS_HPP
#define VLX_ENGINE_PROBE_FILL_STATUS_HPP

#include <cstdint>

namespace vlx::engine
{
    struct ProbeFillStatus
    {
        enum class State
        {
            Idle,
            Filling,
            Lighting,
            Finished,
            Stopped,
            MemoryFull,
            DiskFull
        };

        State state{State::Idle};
        uint32_t foundPlaces{0};
        uint32_t filledPlaces{0};
        uint32_t uncheckedPlaces{0};
        uint32_t litPlaces{0};

        bool isFilling() const { return state == State::Filling || state == State::Lighting; }
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_FILL_STATUS_HPP
