#ifndef VLX_ENGINE_COMPONENTS_POST_PROCESS_VOLUME_HPP
#define VLX_ENGINE_COMPONENTS_POST_PROCESS_VOLUME_HPP

#include "engine/color_grading_settings.hpp"
#include "engine/override.hpp"

#include "vellumix/math/math.hpp"

namespace vlx::engine::components
{
    struct PostProcessVolume
    {
        struct Tones
        {
            Override<math::Vec3> color{ColorGradingSettings::Tones{}.color};
            Override<float> brightness{ColorGradingSettings::Tones{}.brightness};
            Override<float> saturation{ColorGradingSettings::Tones{}.saturation};

            bool operator==(const Tones&) const = default;
        };

        math::Vec3 size{10.0f, 4.0f, 10.0f};
        float fadeDistance{2.0f};
        float priority{0.0f};
        bool wholeScene{false};

        Override<float> temperature{ColorGradingSettings{}.temperature};
        Override<float> tint{ColorGradingSettings{}.tint};
        Override<float> contrast{ColorGradingSettings{}.contrast};
        Override<float> saturation{ColorGradingSettings{}.saturation};
        Tones shadows;
        Tones midtones;
        Tones highlights;

        bool operator==(const PostProcessVolume&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_POST_PROCESS_VOLUME_HPP
