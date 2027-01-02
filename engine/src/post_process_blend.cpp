#include "post_process_blend.hpp"

#include "engine/components/post_process_volume.hpp"
#include "engine/post_process_box.hpp"

#include <algorithm>
#include <limits>
#include <vector>

namespace vlx::engine
{
    static float findStrength(const components::PostProcessVolume& volume, const PostProcessBox& box, const math::Vec3& viewer)
    {
        if(volume.wholeScene)
            return 1.0f;

        const float distance = box.getDistance(viewer);

        if(distance <= 0.0f)
            return 1.0f;

        return distance < volume.fadeDistance ? glm::smoothstep(0.0f, 1.0f, 1.0f - distance / volume.fadeDistance) : 0.0f;
    }

    ColorGradingSettings blendColorGrading(Scene& scene, const math::Vec3& viewer, const ColorGradingSettings& settings)
    {
        struct Mood
        {
            const components::PostProcessVolume* volume{nullptr};
            float strength{0.0f};
            float cubicMeters{0.0f};
        };

        std::vector<Mood> moods;

        scene.each<components::PostProcessVolume>([&](Entity entity, const components::PostProcessVolume& volume)
        {
            const PostProcessBox box = PostProcessBox::make(entity, volume);

            if(const float strength = findStrength(volume, box, viewer); strength > 0.0f)
                moods.push_back({&volume, strength, volume.wholeScene ? std::numeric_limits<float>::max() : box.getCubicMeters()});
        });

        std::ranges::stable_sort(moods, [](const Mood& first, const Mood& second)
        {
            return first.volume->priority != second.volume->priority ? first.volume->priority < second.volume->priority : first.cubicMeters > second.cubicMeters;
        });

        ColorGradingSettings result = settings;

        for(const Mood& mood : moods)
        {
            const auto blend = [&mood]<typename T>(T& value, const Override<T>& wanted)
            {
                if(wanted.enabled)
                    value = glm::mix(value, wanted.value, mood.strength);
            };

            const auto blendTones = [&blend](ColorGradingSettings::Tones& tones, const components::PostProcessVolume::Tones& wanted)
            {
                blend(tones.color, wanted.color);
                blend(tones.brightness, wanted.brightness);
                blend(tones.saturation, wanted.saturation);
            };

            blend(result.temperature, mood.volume->temperature);
            blend(result.tint, mood.volume->tint);
            blend(result.contrast, mood.volume->contrast);
            blend(result.saturation, mood.volume->saturation);
            blendTones(result.shadows, mood.volume->shadows);
            blendTones(result.midtones, mood.volume->midtones);
            blendTones(result.highlights, mood.volume->highlights);
        }

        return result;
    }
} //namespace vlx::engine
