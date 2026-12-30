#ifndef VLX_ENGINE_SHADER_SETTINGS_HPP
#define VLX_ENGINE_SHADER_SETTINGS_HPP

#include "engine/when_missing.hpp"

namespace vlx::engine
{
    struct ShaderSettings
    {
        bool compileAtStart{true};
        WhenMissing whenMissing{WhenMissing::Wait};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SHADER_SETTINGS_HPP
