#ifndef VLX_ENGINE_WHEN_MISSING_HPP
#define VLX_ENGINE_WHEN_MISSING_HPP

#include <cstdint>

namespace vlx::engine
{
    enum class WhenMissing : uint32_t
    {
        Wait,
        ShowLater
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_WHEN_MISSING_HPP
