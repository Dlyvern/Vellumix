#ifndef VLX_ENGINE_WORLD_SETTINGS_HPP
#define VLX_ENGINE_WORLD_SETTINGS_HPP

namespace vlx::engine
{
    struct WorldSettings
    {
        static constexpr float k_minDistance = 32.0f;
        static constexpr float k_maxDistance = 100'000.0f;

        float loadDistance{256.0f};
        bool loadEverything{false};

        bool operator==(const WorldSettings&) const = default;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_WORLD_SETTINGS_HPP
