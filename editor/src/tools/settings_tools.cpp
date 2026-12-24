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
        constexpr std::array<std::string_view, 8> k_views{"lit", "base_color", "normal", "roughness", "metallic", "occlusion", "cascades", "light_count"};
        constexpr std::array<std::string_view, 3> k_curves{"agx", "pbr_neutral", "clamp"};
        constexpr std::array<std::string_view, 3> k_cloudQualities{"low", "medium", "high"};
        constexpr std::array<uint32_t, 4> k_shadowResolutions{512, 1024, 2048, 4096};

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
                {"exposure", toNumber(settings.exposure)},
                {"ambient", toNumber(settings.ambient)},
                {"light_clustering", settings.lightClustering},
                {"cloud_quality", k_cloudQualities[static_cast<size_t>(settings.sky.cloudQuality)]},
                {"aerial_perspective", settings.sky.aerialPerspective},
                {"vsync", settings.vsync},
                {"max_fps", settings.maxFps},
                {"shadows", settings.shadows.enabled},
                {"shadow_resolution", settings.shadows.resolution},
                {"shadow_distance", toNumber(settings.shadows.distance)},
                {"shadow_split_lambda", toNumber(settings.shadows.splitLambda)},
                {"shadow_normal_bias", toNumber(settings.shadows.normalBias)},
                {"shadow_filter_radius", toNumber(settings.shadows.filterRadius)}
            };
        }

        ToolResult setSettings(Editor& editor, const nlohmann::json& arguments)
        {
            EditorSettings settings = editor.getSettings();
            engine::ShadowSettings& shadows = settings.shadows;

            readEnum(arguments, "view", k_views, settings.debugView);
            readEnum(arguments, "tonemap", k_curves, settings.tonemapCurve);
            readClamped(arguments, "exposure", -6.0f, 18.0f, settings.exposure);
            readClamped(arguments, "ambient", 0.0f, 100000.0f, settings.ambient);
            settings.lightClustering = arguments.value("light_clustering", settings.lightClustering);
            readEnum(arguments, "cloud_quality", k_cloudQualities, settings.sky.cloudQuality);
            settings.sky.aerialPerspective = arguments.value("aerial_perspective", settings.sky.aerialPerspective);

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
                    "view": {"type": "string", "enum": ["lit", "base_color", "normal", "roughness", "metallic", "occlusion", "cascades", "light_count"], "description": "What the viewport shows"},
                    "tonemap": {"type": "string", "enum": ["agx", "pbr_neutral", "clamp"]},
                    "exposure": {"type": "number", "minimum": -6, "maximum": 18, "description": "EV100. Sunny day about 15, sunset about 12, dusk about 8, street at night about 3. Higher is darker"},
                    "ambient": {"type": "number", "minimum": 0, "maximum": 100000, "description": "Even ambient light in lux, added to the light of the sky. Default 1, which only keeps the night from going black. Without a Sky in the scene it is the only ambient light, day about 15000"},
                    "cloud_quality": {"type": "string", "enum": ["low", "medium", "high"], "description": "Steps through the cloud layer per pixel: 32, 56 or 96"},
                    "aerial_perspective": {"type": "boolean", "description": "Far geometry fades into the colour of the air. Needs a Sky"},
                    "light_clustering": {"type": "boolean", "description": "Off makes every pixel check every visible light. Same picture, only for comparing speed"},
                    "vsync": {"type": "boolean"},
                    "max_fps": {"type": "integer", "minimum": 0, "maximum": 1000, "description": "0 is unlimited"},
                    "shadows": {"type": "boolean", "description": "Sun shadows on or off"},
                    "shadow_resolution": {"type": "integer", "enum": [512, 1024, 2048, 4096], "description": "Pixels per cascade side"},
                    "shadow_distance": {"type": "number", "minimum": 1, "maximum": 2000, "description": "Metres"},
                    "shadow_split_lambda": {"type": "number", "minimum": 0, "maximum": 1},
                    "shadow_normal_bias": {"type": "number", "minimum": 0, "maximum": 10, "description": "Texels"},
                    "shadow_filter_radius": {"type": "number", "minimum": 0, "maximum": 4, "description": "Texels"}
                }
            })",
            .run = [&](const nlohmann::json& arguments)
            {
                return setSettings(editor, arguments);
            }
        });
    }
} //namespace vlx::editor::tools
