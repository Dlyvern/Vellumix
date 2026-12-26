#ifndef VLX_ENGINE_LOAD_PROGRESS_HPP
#define VLX_ENGINE_LOAD_PROGRESS_HPP

#include <functional>
#include <string>

namespace vlx::engine
{
    struct LoadProgress
    {
        enum class Phase
        {
            Scene,
            Textures
        };

        Phase phase{Phase::Scene};
        std::string step;
        float fraction{0.0f};
    };

    using LoadProgressCallback = std::function<void(const LoadProgress&)>;
} //namespace vlx::engine

#endif //VLX_ENGINE_LOAD_PROGRESS_HPP
