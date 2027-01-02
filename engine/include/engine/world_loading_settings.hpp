#ifndef VLX_ENGINE_WORLD_LOADING_SETTINGS_HPP
#define VLX_ENGINE_WORLD_LOADING_SETTINGS_HPP

#include "engine/when_missing.hpp"

namespace vlx::engine
{
    struct WorldLoadingSettings
    {
        static constexpr int k_minPercent = 25;

        int distancePercent{100};
        WhenMissing whenMissing{WhenMissing::Wait};

        float getDistanceShare() const
        {
            return static_cast<float>(distancePercent) / 100.0f;
        }
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_WORLD_LOADING_SETTINGS_HPP
