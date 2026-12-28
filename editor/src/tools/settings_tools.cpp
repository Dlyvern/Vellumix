#include "tools/settings_tools.hpp"

#include "tools/json_convert.hpp"
#include "tools/tool_registry.hpp"

#include "editor.hpp"
#include "settings_json.hpp"

#include <nlohmann/json.hpp>

namespace vlx::editor::tools
{
    void addSettingsTools(ToolRegistry& tools, Editor& editor)
    {
        tools.add({
            .name = "settings_get",
            .description = "Rendering and display settings of the editor.",
            .inputSchema = R"({"type":"object","properties":{}})",
            .run = [&](const nlohmann::json&)
            {
                return toResult(describeSettings(editor.getSettings()));
            }
        });

        tools.add({
            .name = "settings_set",
            .description = "Change rendering and display settings of the editor. Every argument is optional. Numbers outside their range are clamped. Returns all settings.",
            .inputSchema = R"({
                "type": "object",
                "properties": {
                    "view": {"type": "string", "enum": ["lit", "base_color", "normal", "roughness", "metallic", "occlusion", "cascades", "light_count", "emissive", "motion", "reflections", "mirror_rays", "bounced_light", "contact_shadows"], "description": "What the viewport shows. occlusion is the darker one of the material's own occlusion and ambient_occlusion. motion is how far every pixel moved since the last frame, red sideways, green up and down, black while the camera stands still. reflections is only the light that surfaces mirror. mirror_rays is what the mirrored rays found in the picture, at full brightness, black where nothing was found or the surface is too rough. bounced_light is the light that comes from other things in the picture, without the colour of the surface it falls on. contact_shadows is only the contact shadows, black on white"},
                    "tonemap": {"type": "string", "enum": ["agx", "pbr_neutral", "clamp"]},
                    "anti_aliasing": {"type": "string", "enum": ["off", "fxaa", "taa"], "description": "Smooths the stairs on edges, only in views that show lighting. Default fxaa. taa mixes about 20 frames, so wait 30 frames after a change before a capture. Turn it off to compare with pictures from before it existed"},
                    "sharpness": {"type": "number", "minimum": 0, "maximum": 1, "description": "Only with anti_aliasing taa or with upscaling. Makes the picture crisp again, 0 is off, default 0.3"},
                    "upscaling": {"type": "string", "enum": ["off", "quality", "balanced", "performance"], "description": "Draws the scene with fewer pixels, 1.5, 1.7 or 2 times fewer per side, and builds the full picture from the last frames. upscaler picks how. Only in views that show lighting and with a perspective camera. It mixes many frames, so wait 60 frames after a change before a capture. While it is on, anti_aliasing is not used. Default off, keep it off to compare with older pictures"},
                    "upscaler": {"type": "string", "enum": ["fsr", "dlss"], "description": "Only with upscaling. fsr is AMD FSR 3.1 and works on every card, the default. dlss is NVIDIA DLSS and needs an RTX card. If dlss can not start, this goes back to fsr after one frame, so read it again with settings_get"},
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
                    "reflections": {"type": "boolean", "description": "Shiny surfaces mirror what is on the screen, elsewhere the soft reflection of the sky and the light probes stays. Only in the lit view with a perspective camera. It mixes up to 128 frames, so wait 130 frames after a change before a capture. Default false, slow in scenes full of shiny metal"},
                    "reflection_quality": {"type": "string", "enum": ["low", "medium", "high"], "description": "high follows a ray for every pixel, medium for every fourth pixel, low also smooths only every fourth pixel and takes the least video memory. Default high"},
                    "reflection_roughness_limit": {"type": "number", "minimum": 0.1, "maximum": 1, "description": "Rougher surfaces keep the soft reflection. Default 0.6. 1 lets every surface send rays, slow in every scene"},
                    "bounced_light": {"type": "boolean", "description": "Screen-space bounced light (SSGI): things in the picture light and colour each other, finer than the light probes can. What is not on the screen still comes from the light probes and the sky. Only in the lit view with a perspective camera. It mixes up to 128 frames, so wait 130 frames after a change before a capture. Default false"},
                    "bounced_light_quality": {"type": "string", "enum": ["low", "medium", "high"], "description": "high follows a ray for every pixel, medium for every fourth pixel, low for every sixteenth. Default high"},
                    "light_clustering": {"type": "boolean", "description": "Off makes every pixel check every visible light. Same picture, only for comparing speed"},
                    "model_detail": {"type": "string", "enum": ["full", "high", "normal", "low"], "description": "When far away models switch to simpler versions, for the camera. full never does and draws every triangle, slow in big scenes. The others allow a difference of 0.5, 1 or 2 pixels. Default normal. The light probes have their own, probe_detail"},
                    "vsync": {"type": "boolean"},
                    "max_fps": {"type": "integer", "minimum": 0, "maximum": 1000, "description": "0 is unlimited"},
                    "shadows": {"type": "boolean", "description": "Sun shadows on or off"},
                    "shadow_resolution": {"type": "integer", "enum": [512, 1024, 2048, 4096], "description": "Pixels per cascade side"},
                    "shadow_detail": {"type": "string", "enum": ["full", "high", "normal", "low"], "description": "Like model_detail, for the shadows of the sun and of lamps, measured in pixels of the shadow picture. Default normal"},
                    "shadow_distance": {"type": "number", "minimum": 1, "maximum": 2000, "description": "Metres"},
                    "shadow_split_lambda": {"type": "number", "minimum": 0, "maximum": 1},
                    "shadow_normal_bias": {"type": "number", "minimum": 0, "maximum": 10, "description": "Texels"},
                    "shadow_filter_radius": {"type": "number", "minimum": 0, "maximum": 4, "description": "Texels"},
                    "soft_sun_shadows": {"type": "boolean", "description": "The farther away the thing that casts a sun shadow, the softer the edge. How soft depends on sun_disk_size of the sky. Needs shadows, a sun that casts shadows and a perspective camera. Default false"},
                    "soft_sun_shadow_quality": {"type": "string", "enum": ["low", "medium", "high"], "description": "Places looked at in the shadow map for every pixel in a soft edge: 24, 48 or 96. Default high"},
                    "contact_shadows": {"type": "boolean", "description": "Fine sun shadows right where things touch, where the normal sun shadow is too coarse. Only what is on the screen casts them. Needs shadows, a sun that casts shadows and a perspective camera. Default false"},
                    "contact_shadow_quality": {"type": "string", "enum": ["low", "medium", "high"], "description": "Places looked at on the way to the sun, for every pixel: at most 16, 32 or 64. Default high"},
                    "contact_shadow_length": {"type": "number", "minimum": 0.05, "maximum": 2, "description": "Metres, how long a contact shadow can get. Default 0.3"},
                    "fog_quality": {"type": "string", "enum": ["low", "medium", "high"], "description": "How fine the light in the fog is worked out. Lower is faster and needs less video memory, sun rays and lamp cones get softer edges. Only matters in a scene with a Fog, fog_set adds one. Default high"},
                    "wind_shadow_quality": {"type": "string", "enum": ["low", "medium", "high"], "description": "How often the shadows of lamps, and of the sun in the fog, are drawn again while the wind moves the plants in them: every fourth frame, every second or every frame. Costs nothing without wind. Default high"},
                    "local_shadows": {"type": "boolean", "description": "Shadows of spot and point lights on or off"},
                    "local_shadow_resolution": {"type": "integer", "enum": [512, 1024, 2048], "description": "Pixels per tile side. 32 tiles are shared: a spot takes 1, a point light 6. Video memory: 32, 128 or 512 MB"},
                    "probes": {"type": "boolean", "description": "Default true. Off hides the light probes of every scene. They only work in a scene with a Light Probes component, light_probes_set adds one and holds spacing, detail and strengths. editor_status shows how many are ready"},
                    "probe_detail": {"type": "string", "enum": ["full", "high", "normal", "low"], "description": "Like model_detail, for the pictures the light probes take of their surroundings, measured in pixels of those small pictures. full draws every triangle, the light looks nearly the same and big scenes take very long to fill. Default normal. A change fills the light probes again. How many pixels the pictures have is detail in light_probes_set"},
                    "probe_area_width": {"type": "number", "minimum": 2, "maximum": 512, "description": "Metres around the camera, both ways. At most 64 probes a side and 16384 in all"},
                    "probe_area_height": {"type": "number", "minimum": 2, "maximum": 256, "description": "Metres around the camera, up and down"},
                    "probe_coarse_grid": {"type": "boolean", "description": "A second probe grid around the first, 4 times as wide and high with 4 times the spacing. It lights what the first does not reach or has not looked at yet. Default true, doubles the number of probes"},
                    "probe_looks": {"type": "integer", "minimum": 1, "maximum": 64, "description": "The most probes that take new pictures in one frame. The slow part. Fewer are taken when the GPU needs more than 8 ms for them and more than a third of the time of everything else in the frame"},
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
                EditorSettings settings = editor.getSettings();
                readSettings(arguments, settings);
                editor.setSettings(settings);

                return toResult(describeSettings(editor.getSettings()));
            }
        });
    }
} //namespace vlx::editor::tools
