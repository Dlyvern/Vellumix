#ifndef VLX_ENGINE_WINDOW_SETTINGS_HPP
#define VLX_ENGINE_WINDOW_SETTINGS_HPP

#include "vellumix/gpu/texture.hpp"

namespace vlx::engine
{
    struct WindowSettings
    {
        enum class Mode
        {
            Fullscreen,
            Window
        };

        Mode mode{Mode::Fullscreen};
        gpu::Extent2D resolution{1600, 900};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_WINDOW_SETTINGS_HPP
