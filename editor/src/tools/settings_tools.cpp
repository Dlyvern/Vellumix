#include "tools/settings_tools.hpp"

#include "tools/json_convert.hpp"
#include "tools/tool_registry.hpp"

#include "editor.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>

namespace vlx::editor::tools
{
    namespace
    {
        constexpr std::array<std::string_view, 10> k_views{"lit", "base_color", "normal", "roughness", "metallic", "occlusion", "cascades", "light_count", "emissive", "motion"};
        constexpr std::array<std::string_view, 3> k_curves{"agx", "pbr_neutral", "clamp"};
        constexpr std::array<std::string_view, 3> k_antiAliasings{"off", "fxaa", "taa"};
        constexpr std::array<std::string_view, 3> k_qualities{"low", "medium", "high"};
        constexpr std::array<uint32_t, 4> k_shadowResolutions{512, 1024, 2048, 4096};
        constexpr std::array<uint32_t, 3> k_localShadowResolutions{512, 1024, 2048};

        template<typename Enum, size_t Count>
        void readEnum(const nlohmann::json& arguments, const char* key, const std::array<std::string_view, Count>& names, Enum& value)
        {
            if(!arguments.contains(key))
                return;

            const std::string name = arguments.at(key).get<std::string>();
            const auto found = std::find(names.begin(), names.end(), name);

            if(found == names.end())
                throw std::invalid_argument(std::format("\"{}\" is not a valid {}", name, key));

            value = static_cast<Enum>(found - names.begin());
        }

        void readClamped(const nlohmann::json& arguments, const char* key, float minimum, float maximum, float& value)
        {
            if(read(arguments, key, value))
                value = std::clamp(value, minimum, maximum);
        }

        nlohmann::json describe(const EditorSettings& settings)
        {
            return
            {
                {"view", k_views[static_cast<size_t>(settings.debugView)]},
                {"tonemap", k_curves[static_cast<size_t>(settings.tonemapCurve)]},
                {"anti_aliasing", k_antiAliasings[static_cast<size_t>(settings.antiAliasing)]},
                {"sharpness", toNumber(settings.sharpness)},
                {"exposure", toNumber(settings.exposure)},
                {"auto_exposure", settings.autoExposure.enabled},
                {"exposure_compensation", toNumber(settings.autoExposure.compensation)},
                {"exposure_min", toNumber(settings.autoExposure.minimum)},
                {"exposure_max", toNumber(settings.autoExposure.maximum)},
                {"exposure_speed", toNumber(settings.autoExposure.speed)},
                {"ambient", toNumber(settings.ambient)},
                {"emissive_strength", toNumber(settings.emissiveStrength)},
                {"light_clustering", settings.lightClustering},
                {"cloud_quality", k_qualities[static_cast<size_t>(settings.sky.cloudQuality)]},
                {"aerial_perspective", settings.sky.aerialPerspective},
                {"ambient_occlusion", settings.ambientOcclusion.enabled},
                {"ambient_occlusion_strength", toNumber(settings.ambientOcclusion.strength)},
                {"ambient_occlusion_radius", toNumber(settings.ambientOcclusion.radius)},
                {"ambient_occlusion_quality", k_qualities[static_cast<size_t>(settings.ambientOcclusion.quality)]},
                {"bloom", settings.bloom.enabled},
                {"bloom_strength", toNumber(settings.bloom.strength)},
                {"bloom_radius", toNumber(settings.bloom.radius)},
                {"vsync", settings.vsync},
                {"max_fps", settings.maxFps},
                {"shadows", settings.shadows.enabled},
                {"shadow_resolution", settings.shadows.resolution},
                {"shadow_distance", toNumber(settings.shadows.distance)},
                {"shadow_split_lambda", toNumber(settings.shadows.splitLambda)},
                {"shadow_normal_bias", toNumber(settings.shadows.normalBias)},
                {"shadow_filter_radius", toNumber(settings.shadows.filterRadius)},
                {"local_shadows", settings.shadows.localLights},
                {"local_shadow_resolution", settings.shadows.localResolution},
                {"probes", settings.probes.enabled},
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

        ToolResult setSettings(Editor& editor, const nlohmann::json& arguments)
        {
            EditorSettings settings = editor.getSettings();
            engine::ShadowSettings& shadows = settings.shadows;

            readEnum(arguments, "view", k_views, settings.debugView);
            readEnum(arguments, "tonemap", k_curves, settings.tonemapCurve);
            readEnum(arguments, "anti_aliasing", k_antiAliasings, settings.antiAliasing);
            readClamped(arguments, "sharpness", 0.0f, 1.0f, settings.sharpness);
            readClamped(arguments, "exposure", -6.0f, 18.0f, settings.exposure);

            engine::AutoExposureSettings& autoExposure = settings.autoExposure;
            autoExposure.enabled = arguments.value("auto_exposure", autoExposure.enabled && !arguments.contains("exposure"));
            readClamped(arguments, "exposure_compensation", -5.0f, 5.0f, autoExposure.compensation);
            readClamped(arguments, "exposure_min", -6.0f, 18.0f, autoExposure.minimum);
            readClamped(arguments, "exposure_max", -6.0f, 18.0f, autoExposure.maximum);
            readClamped(arguments, "exposure_speed", 0.1f, 20.0f, autoExposure.speed);

            if(autoExposure.minimum > autoExposure.maximum)
                return ToolResult::error("exposure_min must not be above exposure_max");

            readClamped(arguments, "ambient", 0.0f, 100000.0f, settings.ambient);
            readClamped(arguments, "emissive_strength", 0.0f, 100.0f, settings.emissiveStrength);
            settings.lightClustering = arguments.value("light_clustering", settings.lightClustering);
            readEnum(arguments, "cloud_quality", k_qualities, settings.sky.cloudQuality);
            settings.sky.aerialPerspective = arguments.value("aerial_perspective", settings.sky.aerialPerspective);

            engine::AmbientOcclusionSettings& occlusion = settings.ambientOcclusion;
            occlusion.enabled = arguments.value("ambient_occlusion", occlusion.enabled);
            readClamped(arguments, "ambient_occlusion_strength", 0.0f, engine::AmbientOcclusionSettings::k_maxStrength, occlusion.strength);
            readClamped(arguments, "ambient_occlusion_radius", engine::AmbientOcclusionSettings::k_minRadius, engine::AmbientOcclusionSettings::k_maxRadius, occlusion.radius);
            readEnum(arguments, "ambient_occlusion_quality", k_qualities, occlusion.quality);

            settings.bloom.enabled = arguments.value("bloom", settings.bloom.enabled);
            readClamped(arguments, "bloom_strength", 0.0f, 0.5f, settings.bloom.strength);
            readClamped(arguments, "bloom_radius", 0.0f, 1.0f, settings.bloom.radius);

            settings.vsync = arguments.value("vsync", settings.vsync);
            settings.maxFps = std::clamp(arguments.value("max_fps", settings.maxFps), 0, 1000);

            shadows.enabled = arguments.value("shadows", shadows.enabled);
            read(arguments, "shadow_resolution", shadows.resolution);

            if(std::find(k_shadowResolutions.begin(), k_shadowResolutions.end(), shadows.resolution) == k_shadowResolutions.end())
                return ToolResult::error("shadow_resolution must be 512, 1024, 2048 or 4096");

            readClamped(arguments, "shadow_distance", 1.0f, 2000.0f, shadows.distance);
            readClamped(arguments, "shadow_split_lambda", 0.0f, 1.0f, shadows.splitLambda);
            readClamped(arguments, "shadow_normal_bias", 0.0f, 10.0f, shadows.normalBias);
            readClamped(arguments, "shadow_filter_radius", 0.0f, 4.0f, shadows.filterRadius);

            shadows.localLights = arguments.value("local_shadows", shadows.localLights);
            read(arguments, "local_shadow_resolution", shadows.localResolution);

            if(std::find(k_localShadowResolutions.begin(), k_localShadowResolutions.end(), shadows.localResolution) == k_localShadowResolutions.end())
                return ToolResult::error("local_shadow_resolution must be 512, 1024 or 2048");

            engine::ProbeSettings& probes = settings.probes;
            probes.enabled = arguments.value("probes", probes.enabled);
            readClamped(arguments, "probe_area_width", 2.0f, 512.0f, probes.areaWidth);
            readClamped(arguments, "probe_area_height", 2.0f, 256.0f, probes.areaHeight);
            probes.coarseGrid = arguments.value("probe_coarse_grid", probes.coarseGrid);
            probes.looksPerFrame = static_cast<uint32_t>(std::clamp(arguments.value("probe_looks", static_cast<int>(probes.looksPerFrame)), 1, 64));
            probes.relightsPerFrame = static_cast<uint32_t>(std::clamp(arguments.value("probe_relights", static_cast<int>(probes.relightsPerFrame)), 1, 4096));
            probes.cacheMegabytes = static_cast<uint32_t>(std::clamp(arguments.value("probe_picture_memory", static_cast<int>(probes.cacheMegabytes)), 0, 16384));
            probes.restWhenStill = arguments.value("probe_rest", probes.restWhenStill);
            probes.manyBounces = arguments.value("probe_many_bounces", probes.manyBounces);
            probes.reflections = arguments.value("probe_reflections", probes.reflections);
            probes.showProbes = arguments.value("show_probes", probes.showProbes);

            editor.setSettings(settings);

            return toResult(describe(editor.getSettings()));
        }
    } //namespace

    void addSettingsTools(ToolRegistry& tools, Editor& editor)
    {
        tools.add({
            .name = "settings_get",
            .description = "Rendering and display settings of the editor.",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                return toResult(describe(editor.getSettings()));
            }
        });

        tools.add({
            .name = "settings_set",
            .description = "Change rendering and display settings of the editor. Every argument is optional. Numbers outside their range are clamped. Returns all settings.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "view": {"type": "string", "enum": ["lit", "base_color", "normal", "roughness", "metallic", "occlusion", "cascades", "light_count", "emissive", "motion"], "description": "What the viewport shows. occlusion is the darker one of the material's own occlusion and ambient_occlusion. motion is how far every pixel moved since the last frame, red sideways, green up and down, black while the camera stands still"},
                    "tonemap": {"type": "string", "enum": ["agx", "pbr_neutral", "clamp"]},
                    "anti_aliasing": {"type": "string", "enum": ["off", "fxaa", "taa"], "description": "Smooths the stairs on edges, only in views that show lighting. Default fxaa. taa mixes about 20 frames, so wait 30 frames after a change before a capture. Turn it off to compare with pictures from before it existed"},
                    "sharpness": {"type": "number", "minimum": 0, "maximum": 1, "description": "Only with anti_aliasing taa. Makes the picture crisp again after TAA, 0 is off, default 0.3"},
                    "exposure": {"type": "number", "minimum": -6, "maximum": 18, "description": "EV100. Setting it turns auto_exposure off. Sunny day about 15, sunset about 12, dusk about 8, room with a few lamps 2 to 4. Higher is darker"},
                    "auto_exposure": {"type": "boolean", "description": "The camera adapts to the brightness of the picture, default true. After a change of light or view call frames_wait with until_ready before viewport_capture. Off keeps the exposure of that moment"},
                    "exposure_compensation": {"type": "number", "minimum": -5, "maximum": 5, "description": "Auto exposure only. +1 is twice as bright"},
                    "exposure_min": {"type": "number", "minimum": -6, "maximum": 18, "description": "Auto exposure only, EV100. Keeps dark places dark, default 0"},
                    "exposure_max": {"type": "number", "minimum": -6, "maximum": 18, "description": "Auto exposure only, EV100, default 18"},
                    "exposure_speed": {"type": "number", "minimum": 0.1, "maximum": 20, "description": "Auto exposure only. At 3 the camera has adapted after about a second"},
                    "ambient": {"type": "number", "minimum": 0, "maximum": 100000, "description": "Even ambient light in lux, added to the light of the sky. Default 0, so a scene without lights is black. Without a Sky in the scene it is the only ambient light, day about 15000"},
                    "emissive_strength": {"type": "number", "minimum": 0, "maximum": 100, "description": "Multiplies the glow of every emissive material. Default 1, imported materials glow at 500 cd/m2"},
                    "bloom": {"type": "boolean", "description": "Glow around bright things"},
                    "bloom_strength": {"type": "number", "minimum": 0, "maximum": 0.5, "description": "Share of the picture replaced by its blurred copy. Default 0.04"},
                    "bloom_radius": {"type": "number", "minimum": 0, "maximum": 1, "description": "0 is a tight glow, 1 a wide haze. Default 0.7"},
                    "cloud_quality": {"type": "string", "enum": ["low", "medium", "high"], "description": "Steps through the cloud layer per pixel: 32, 56 or 96"},
                    "aerial_perspective": {"type": "boolean", "description": "Far geometry fades into the colour of the air. Needs a Sky"},
                    "ambient_occlusion": {"type": "boolean", "description": "Darkens corners, gaps and the ground under things. Only the light of the sky, the light probes and ambient gets darker, never the sun or a lamp. Default true"},
                    "ambient_occlusion_strength": {"type": "number", "minimum": 0, "maximum": 4, "description": "1 is as dark as in reality, the default"},
                    "ambient_occlusion_radius": {"type": "number", "minimum": 0.1, "maximum": 5, "description": "Metres, how far away things can still darken a surface. Default 1"},
                    "ambient_occlusion_quality": {"type": "string", "enum": ["low", "medium", "high"], "description": "Places looked at around every pixel: 16, 36 or 64. Default high"},
                    "light_clustering": {"type": "boolean", "description": "Off makes every pixel check every visible light. Same picture, only for comparing speed"},
                    "vsync": {"type": "boolean"},
                    "max_fps": {"type": "integer", "minimum": 0, "maximum": 1000, "description": "0 is unlimited"},
                    "shadows": {"type": "boolean", "description": "Sun shadows on or off"},
                    "shadow_resolution": {"type": "integer", "enum": [512, 1024, 2048, 4096], "description": "Pixels per cascade side"},
                    "shadow_distance": {"type": "number", "minimum": 1, "maximum": 2000, "description": "Metres"},
                    "shadow_split_lambda": {"type": "number", "minimum": 0, "maximum": 1},
                    "shadow_normal_bias": {"type": "number", "minimum": 0, "maximum": 10, "description": "Texels"},
                    "shadow_filter_radius": {"type": "number", "minimum": 0, "maximum": 4, "description": "Texels"},
                    "local_shadows": {"type": "boolean", "description": "Shadows of spot and point lights on or off"},
                    "local_shadow_resolution": {"type": "integer", "enum": [512, 1024, 2048], "description": "Pixels per tile side. 32 tiles are shared: a spot takes 1, a point light 6. Video memory: 32, 128 or 512 MB"},
                    "probes": {"type": "boolean", "description": "Default true. Off hides the light probes of every scene. They only work in a scene with a Light Probes component, light_probes_set adds one and holds spacing, detail and strengths. editor_status shows how many are ready"},
                    "probe_area_width": {"type": "number", "minimum": 2, "maximum": 512, "description": "Metres around the camera, both ways. At most 64 probes a side and 16384 in all"},
                    "probe_area_height": {"type": "number", "minimum": 2, "maximum": 256, "description": "Metres around the camera, up and down"},
                    "probe_coarse_grid": {"type": "boolean", "description": "A second probe grid around the first, 4 times as wide and high with 4 times the spacing. It lights what the first does not reach or has not looked at yet. Default true, doubles the number of probes"},
                    "probe_looks": {"type": "integer", "minimum": 1, "maximum": 64, "description": "Probes that take new pictures each frame. The slow part"},
                    "probe_relights": {"type": "integer", "minimum": 1, "maximum": 4096, "description": "Probes that work out their light again each frame. The cheap part"},
                    "probe_picture_memory": {"type": "integer", "minimum": 0, "maximum": 16384, "description": "Megabytes of main memory for the pictures of places the camera has been, so coming back needs no new looks. Default 1024, 0 means off"},
                    "probe_rest": {"type": "boolean", "description": "Probes stop taking pictures once all are up to date and start again when an object or material changes. Light is still worked out every frame. Default true"},
                    "probe_many_bounces": {"type": "boolean", "description": "Light goes on from wall to wall. Default true. Off means sun, lamps and glow bounce once"},
                    "probe_reflections": {"type": "boolean", "description": "Shiny things softly reflect the room around them. Default true. Off means they reflect only the sky, so metal is black in rooms"},
                    "show_probes": {"type": "boolean", "description": "Draws every probe as a ball in its own light. Red is inside a wall and off, blue has not looked yet"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return setSettings(editor, arguments);
            }
        });
    }
} //namespace vlx::editor::tools
