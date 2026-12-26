#ifndef VLX_ENGINE_ANTI_ALIASING_HPP
#define VLX_ENGINE_ANTI_ALIASING_HPP

#include <cstdint>

namespace vlx::engine
{
    enum class AntiAliasing : uint32_t
    {
        Off = 0,
        Fxaa = 1
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_ANTI_ALIASING_HPP
