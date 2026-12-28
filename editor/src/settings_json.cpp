#include "settings_json.hpp"

#include "tools/json_convert.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>

namespace vlx::editor
{
    namespace
    {
        constexpr std::array<std::string_view, 14> k_views{"lit", "base_color", "normal", "roughness", "metallic", "occlusion", "cascades", "light_count", "emissive", "motion", "reflections", "mirror_rays", "bounced_light", "contact_shadows"};
        constexpr std::array<std::string_view, 3> k_curves{"agx", "pbr_neutral", "clamp"};
        constexpr std::array<std::string_view, 3> k_antiAliasings{"off", "fxaa", "taa"};
        constexpr std::array<std::string_view, 4> k_upscalings{"off", "quality", "balanced", "performance"};
        constexpr std::array<std::string_view, 2> k_upscalingMethods{"fsr", "dlss"};
        constexpr std::array<std::string_view, 3> k_qualities{"low", "medium", "high"};
        constexpr std::array<std::string_view, 4> k_details{"full", "high", "normal", "low"};
        constexpr std::array<uint32_t, 4> k_shadowResolutions{512, 1024, 2048, 4096};
        constexpr std::array<uint32_t, 3> k_localShadowResolutions{512, 1024, 2048};

        template<typename Enum, size_t Count>
        void readEnum(const nlohmann::json& values, const char* key, const std::array<std::string_view, Count>& names, Enum& value)
        {
            if(!values.contains(key))
                return;

            const std::string name = values.at(key).get<std::string>();
            const auto found = std::find(names.begin(), names.end(), name);

            if(found == names.end())
                throw std::invalid_argument(std::format("\"{}\" is not a valid {}", name, key));

            value = static_cast<Enum>(found - names.begin());
        }

        void readClamped(const nlohmann::json& values, const char* key, float minimum, float maximum, float& value)
        {
            if(tools::read(values, key, value))
                value = std::clamp(value, minimum, maximum);
        }
    } //namespace

    nlohmann::json describeSettings(const EditorSettings& settings)
    {
        using tools::toNumber;

        return
        {
            {"view", k_views[static_cast<size_t>(settings.debugView)]},
            {"tonemap", k_curves[static_cast<size_t>(settings.tonemapCurve)]},
            {"anti_aliasing", k_antiAliasings[static_cast<size_t>(settings.antiAliasing)]},
            {"sharpness", toNumber(settings.sharpness)},
            {"upscaling", k_upscalings[static_cast<size_t>(settings.upscaling)]},
            {"upscaler", k_upscalingMethods[static_cast<size_t>(settings.upscalingMethod)]},
            {"exposure", toNumber(settings.exposure)},
            {"auto_exposure", settings.autoExposure.enabled},
            {"exposure_compensation", toNumber(settings.autoExposure.compensation)},
            {"exposure_min", toNumber(settings.autoExposure.minimum)},
            {"exposure_max", toNumber(settings.autoExposure.maximum)},
            {"exposure_speed", toNumber(settings.autoExposure.speed)},
            {"ambient", toNumber(settings.ambient)},
            {"emissive_strength", toNumber(settings.emissiveStrength)},
            {"light_clustering", settings.lightClustering},
            {"model_detail", k_details[static_cast<size_t>(settings.modelDetail)]},
            {"cloud_quality", k_qualities[static_cast<size_t>(settings.sky.cloudQuality)]},
            {"aerial_perspective", settings.sky.aerialPerspective},
            {"ambient_occlusion", settings.ambientOcclusion.enabled},
            {"ambient_occlusion_strength", toNumber(settings.ambientOcclusion.strength)},
            {"ambient_occlusion_radius", toNumber(settings.ambientOcclusion.radius)},
            {"ambient_occlusion_quality", k_qualities[static_cast<size_t>(settings.ambientOcclusion.quality)]},
            {"reflections", settings.reflections.enabled},
            {"reflection_quality", k_qualities[static_cast<size_t>(settings.reflections.quality)]},
            {"reflection_roughness_limit", toNumber(settings.reflections.roughnessLimit)},
            {"bounced_light", settings.bouncedLight.enabled},
            {"bounced_light_quality", k_qualities[static_cast<size_t>(settings.bouncedLight.quality)]},
            {"bloom", settings.bloom.enabled},
            {"bloom_strength", toNumber(settings.bloom.strength)},
            {"bloom_radius", toNumber(settings.bloom.radius)},
            {"vsync", settings.vsync},
            {"max_fps", settings.maxFps},
            {"gpu", settings.gpu},
            {"shadows", settings.shadows.enabled},
            {"shadow_resolution", settings.shadows.resolution},
            {"shadow_detail", k_details[static_cast<size_t>(settings.shadows.detail)]},
            {"shadow_distance", toNumber(settings.shadows.distance)},
            {"shadow_split_lambda", toNumber(settings.shadows.splitLambda)},
            {"shadow_normal_bias", toNumber(settings.shadows.normalBias)},
            {"shadow_filter_radius", toNumber(settings.shadows.filterRadius)},
            {"soft_sun_shadows", settings.shadows.softSun},
            {"soft_sun_shadow_quality", k_qualities[static_cast<size_t>(settings.shadows.softSunQuality)]},
            {"contact_shadows", settings.contactShadows.enabled},
            {"contact_shadow_quality", k_qualities[static_cast<size_t>(settings.contactShadows.quality)]},
            {"contact_shadow_length", toNumber(settings.contactShadows.length)},
            {"fog_quality", k_qualities[static_cast<size_t>(settings.fog.quality)]},
            {"wind_shadow_quality", k_qualities[static_cast<size_t>(settings.shadows.windQuality)]},
            {"local_shadows", settings.shadows.localLights},
            {"local_shadow_resolution", settings.shadows.localResolution},
            {"probes", settings.probes.enabled},
            {"probe_detail", k_details[static_cast<size_t>(settings.probes.detail)]},
            {"probe_area_width", toNumber(settings.probes.areaWidth)},
            {"probe_area_height", toNumber(settings.probes.areaHeight)},
            {"probe_coarse_grid", settings.probes.coarseGrid},
            {"probe_looks", settings.probes.looksPerFrame},
            {"probe_relights", settings.probes.relightsPerFrame},
            {"probe_picture_memory", settings.probes.cacheMegabytes},
            {"probe_rest", settings.probes.restWhenStill},
            {"probe_many_bounces", settings.probes.manyBounces},
            {"probe_reflections", settings.probes.reflections},
            {"show_probes", settings.probes.showProbes}
        };
    }

    void readSettings(const nlohmann::json& values, EditorSettings& settings)
    {
        using tools::read;

        engine::ShadowSettings& shadows = settings.shadows;

        readEnum(values, "view", k_views, settings.debugView);
        readEnum(values, "tonemap", k_curves, settings.tonemapCurve);
        readEnum(values, "anti_aliasing", k_antiAliasings, settings.antiAliasing);
        readClamped(values, "sharpness", 0.0f, 1.0f, settings.sharpness);
        readEnum(values, "upscaling", k_upscalings, settings.upscaling);
        readEnum(values, "upscaler", k_upscalingMethods, settings.upscalingMethod);
        readClamped(values, "exposure", -6.0f, 18.0f, settings.exposure);

        engine::AutoExposureSettings& autoExposure = settings.autoExposure;
        autoExposure.enabled = values.value("auto_exposure", autoExposure.enabled && !values.contains("exposure"));
        readClamped(values, "exposure_compensation", -5.0f, 5.0f, autoExposure.compensation);
        readClamped(values, "exposure_min", -6.0f, 18.0f, autoExposure.minimum);
        readClamped(values, "exposure_max", -6.0f, 18.0f, autoExposure.maximum);
        readClamped(values, "exposure_speed", 0.1f, 20.0f, autoExposure.speed);

        if(autoExposure.minimum > autoExposure.maximum)
            throw std::invalid_argument("exposure_min must not be above exposure_max");

        readClamped(values, "ambient", 0.0f, 100000.0f, settings.ambient);
        readClamped(values, "emissive_strength", 0.0f, 100.0f, settings.emissiveStrength);
        settings.lightClustering = values.value("light_clustering", settings.lightClustering);
        readEnum(values, "model_detail", k_details, settings.modelDetail);
        readEnum(values, "cloud_quality", k_qualities, settings.sky.cloudQuality);
        settings.sky.aerialPerspective = values.value("aerial_perspective", settings.sky.aerialPerspective);

        engine::AmbientOcclusionSettings& occlusion = settings.ambientOcclusion;
        occlusion.enabled = values.value("ambient_occlusion", occlusion.enabled);
        readClamped(values, "ambient_occlusion_strength", 0.0f, engine::AmbientOcclusionSettings::k_maxStrength, occlusion.strength);
        readClamped(values, "ambient_occlusion_radius", engine::AmbientOcclusionSettings::k_minRadius, engine::AmbientOcclusionSettings::k_maxRadius, occlusion.radius);
        readEnum(values, "ambient_occlusion_quality", k_qualities, occlusion.quality);

        engine::ReflectionSettings& reflections = settings.reflections;
        reflections.enabled = values.value("reflections", reflections.enabled);
        readEnum(values, "reflection_quality", k_qualities, reflections.quality);
        readClamped(values, "reflection_roughness_limit", engine::ReflectionSettings::k_minRoughnessLimit, engine::ReflectionSettings::k_maxRoughnessLimit, reflections.roughnessLimit);

        settings.bouncedLight.enabled = values.value("bounced_light", settings.bouncedLight.enabled);
        readEnum(values, "bounced_light_quality", k_qualities, settings.bouncedLight.quality);

        engine::ContactShadowSettings& contactShadows = settings.contactShadows;
        contactShadows.enabled = values.value("contact_shadows", contactShadows.enabled);
        readEnum(values, "contact_shadow_quality", k_qualities, contactShadows.quality);
        readClamped(values, "contact_shadow_length", engine::ContactShadowSettings::k_minLength, engine::ContactShadowSettings::k_maxLength, contactShadows.length);

        readEnum(values, "fog_quality", k_qualities, settings.fog.quality);

        settings.bloom.enabled = values.value("bloom", settings.bloom.enabled);
        readClamped(values, "bloom_strength", 0.0f, 0.5f, settings.bloom.strength);
        readClamped(values, "bloom_radius", 0.0f, 1.0f, settings.bloom.radius);

        settings.vsync = values.value("vsync", settings.vsync);
        settings.maxFps = std::clamp(values.value("max_fps", settings.maxFps), 0, 1000);
        settings.gpu = values.value("gpu", settings.gpu);

        shadows.enabled = values.value("shadows", shadows.enabled);
        read(values, "shadow_resolution", shadows.resolution);

        if(std::find(k_shadowResolutions.begin(), k_shadowResolutions.end(), shadows.resolution) == k_shadowResolutions.end())
            throw std::invalid_argument("shadow_resolution must be 512, 1024, 2048 or 4096");

        readEnum(values, "shadow_detail", k_details, shadows.detail);
        readClamped(values, "shadow_distance", 1.0f, 2000.0f, shadows.distance);
        readClamped(values, "shadow_split_lambda", 0.0f, 1.0f, shadows.splitLambda);
        readClamped(values, "shadow_normal_bias", 0.0f, 10.0f, shadows.normalBias);
        readClamped(values, "shadow_filter_radius", 0.0f, 4.0f, shadows.filterRadius);
        shadows.softSun = values.value("soft_sun_shadows", shadows.softSun);
        readEnum(values, "soft_sun_shadow_quality", k_qualities, shadows.softSunQuality);
        readEnum(values, "wind_shadow_quality", k_qualities, shadows.windQuality);

        shadows.localLights = values.value("local_shadows", shadows.localLights);
        read(values, "local_shadow_resolution", shadows.localResolution);

        if(std::find(k_localShadowResolutions.begin(), k_localShadowResolutions.end(), shadows.localResolution) == k_localShadowResolutions.end())
            throw std::invalid_argument("local_shadow_resolution must be 512, 1024 or 2048");

        engine::ProbeSettings& probes = settings.probes;
        probes.enabled = values.value("probes", probes.enabled);
        readEnum(values, "probe_detail", k_details, probes.detail);
        readClamped(values, "probe_area_width", 2.0f, 512.0f, probes.areaWidth);
        readClamped(values, "probe_area_height", 2.0f, 256.0f, probes.areaHeight);
        probes.coarseGrid = values.value("probe_coarse_grid", probes.coarseGrid);
        probes.looksPerFrame = static_cast<uint32_t>(std::clamp(values.value("probe_looks", static_cast<int>(probes.looksPerFrame)), 1, 64));
        probes.relightsPerFrame = static_cast<uint32_t>(std::clamp(values.value("probe_relights", static_cast<int>(probes.relightsPerFrame)), 1, 4096));
        probes.cacheMegabytes = static_cast<uint32_t>(std::clamp(values.value("probe_picture_memory", static_cast<int>(probes.cacheMegabytes)), 0, 16384));
        probes.restWhenStill = values.value("probe_rest", probes.restWhenStill);
        probes.manyBounces = values.value("probe_many_bounces", probes.manyBounces);
        probes.reflections = values.value("probe_reflections", probes.reflections);
        probes.showProbes = values.value("show_probes", probes.showProbes);
    }
} //namespace vlx::editor
