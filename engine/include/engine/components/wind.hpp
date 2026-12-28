#ifndef VLX_ENGINE_COMPONENTS_WIND_HPP
#define VLX_ENGINE_COMPONENTS_WIND_HPP

namespace vlx::engine::components
{
    struct Wind
    {
        float direction{30.0f};
        float strength{4.0f};
        float gusts{0.5f};

        bool operator==(const Wind&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_WIND_HPP
