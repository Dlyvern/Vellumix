#include "tools/settings_tools.hpp"

#include "tools/json_convert.hpp"
#include "tools/tool_registry.hpp"

#include "editor.hpp"
#include "settings_json.hpp"

#include <nlohmann/json.hpp>

#include <map>
#include <string>

namespace vlx::editor::tools
{
    void addSettingsTools(ToolRegistry& tools, Editor& editor)
    {
        static const std::map<std::string, std::string> k_notes
        {
            {"view", "What the viewport shows. occlusion is the darker one of the material's own occlusion and ambient_occlusion. motion is how far every pixel moved since the last frame, red sideways, green up and down, black while the camera stands still. reflections is only the light that surfaces mirror. mirror_rays is what the mirrored rays found in the picture, at full brightness, black where nothing was found or the surface is too rough. bounced_light is the light that comes from other things in the picture, without the colour of the surface it falls on. contact_shadows is only the contact shadows, black on white. texture_detail is green where the textures are as sharp as the picture can show, yellow one level and red two or more levels too blurry because texture_streaming has not loaded them yet or texture_memory is too small. local_exposure is how bright the area around every pixel is, orange where local exposure makes it darker, blue where it makes it brighter"},
            {"anti_aliasing", "Smooths the stairs on edges, only in views that show lighting. Default fxaa. taa mixes about 20 frames, so wait 30 frames after a change before a capture. Turn it off to compare with pictures from before it existed"},
            {"sharpness", "Only with anti_aliasing taa or with upscaling. Makes the picture crisp again, 0 is off, default 0.3"},
            {"upscaling", "Draws the scene with fewer pixels, 1.5, 1.7 or 2 times fewer per side, and builds the full picture from the last frames. upscaler picks how. Only in views that show lighting and with a perspective camera. It mixes many frames, so wait 60 frames after a change before a capture. While it is on, anti_aliasing is not used. Default off, keep it off to compare with older pictures"},
            {"upscaler", "Only with upscaling. fsr is AMD FSR 3.1 and works on every card, the default. dlss is NVIDIA DLSS and needs an RTX card. If dlss can not start, this goes back to fsr after one frame, so read it again with settings_get"},
            {"render_scale", "Percent of the viewport size per side, 50 draws a quarter of the pixels and stretches the finished picture. With upscaling, the picture that upscaling builds gets smaller. Only in views that show lighting. A capture keeps the size of the viewport. Default 100, keep it there to compare pictures"},
            {"texture_quality", "The longer side of a model texture is at most 2048 (high), 1024 (normal) or 512 pixels (low), full is no limit and the default. A change reads the textures again, the next tool call waits until they are there"},
            {"texture_streaming", "Loads only the mipmaps that can be seen from the distance of the camera, in all directions. Standing still the picture is the same as with everything loaded. viewport_capture and viewport_capture_views wait until the textures are sharp. Off keeps everything in video memory"},
            {"texture_memory", "Only with texture_streaming. MB of video memory for model textures, 0 takes what is free. When it is full, textures outside the picture get softer first, then all others step by step"},
            {"exposure", "EV100. Setting it turns auto_exposure off. Sunny day about 15, sunset about 12, dusk about 8, room with a few lamps 2 to 4. Higher is darker"},
            {"auto_exposure", "The camera adapts to the brightness of the picture, default true. After a change of light or view call frames_wait with until_ready before viewport_capture. Off keeps the exposure of that moment"},
            {"exposure_compensation", "Auto exposure only. +1 is twice as bright"},
            {"exposure_min", "Auto exposure only, EV100. Keeps dark places dark, default 0"},
            {"exposure_max", "Auto exposure only, EV100, default 18"},
            {"exposure_speed", "Auto exposure only. At 3 the camera has adapted after about a second"},
            {"local_exposure_highlight_contrast", "Below 1, bright areas get darker while the rest of the picture stays, like the street behind a window. Only in the lit view. Default 0.8, 1 is off, below 0.5 looks painted. Set it to 1 to compare with pictures from before it existed"},
            {"local_exposure_shadow_contrast", "Below 1, dark areas get brighter while the rest of the picture stays, like a room beside a sunny street. Only in the lit view. Default 0.8, 1 is off, below 0.5 looks painted. Set it to 1 to compare with pictures from before it existed"},
            {"local_exposure_detail_strength", "How strong small differences inside an area are. Above 1 is crisper, below 1 softer, default 1 is off"},
            {"ambient", "Even ambient light in lux, added to the light of the sky. Default 0, so a scene without lights is black. Without a Sky in the scene it is the only ambient light, day about 15000"},
            {"emissive_strength", "Multiplies the glow of every emissive material. Default 1, imported materials glow at 500 cd/m2"},
            {"bloom", "Glow around bright things"},
            {"bloom_strength", "Share of the picture replaced by its blurred copy. Default 0.04"},
            {"bloom_radius", "0 is a tight glow, 1 a wide haze. Default 0.7"},
            {"cloud_quality", "Steps through the cloud layer per pixel: 32, 56 or 96"},
            {"aerial_perspective", "Far geometry fades into the colour of the air. Needs a Sky"},
            {"ambient_occlusion", "Darkens corners, gaps and the ground under things. Only the light of the sky, the light probes and ambient gets darker, never the sun or a lamp. Default true"},
            {"ambient_occlusion_strength", "1 is as dark as in reality, the default"},
            {"ambient_occlusion_radius", "Metres, how far away things can still darken a surface. Default 1"},
            {"ambient_occlusion_quality", "Places looked at around every pixel: 16, 36 or 64. Default high"},
            {"reflections", "Shiny surfaces mirror what is on the screen, elsewhere the soft reflection of the sky and the light probes stays. Only in the lit view with a perspective camera. It mixes up to 128 frames, so wait 130 frames after a change before a capture. Default false, slow in scenes full of shiny metal"},
            {"reflection_quality", "high follows a ray for every pixel, medium for every fourth pixel, low also smooths only every fourth pixel and takes the least video memory. Default high"},
            {"reflection_roughness_limit", "Rougher surfaces keep the soft reflection. Default 0.6. 1 lets every surface send rays, slow in every scene"},
            {"bounced_light", "Screen-space bounced light (SSGI): things in the picture light and colour each other, finer than the light probes can. What is not on the screen still comes from the light probes and the sky. Only in the lit view with a perspective camera. It mixes up to 128 frames, so wait 130 frames after a change before a capture. Default false"},
            {"bounced_light_quality", "high follows a ray for every pixel, medium for every fourth pixel, low for every sixteenth. Default high"},
            {"light_clustering", "Off makes every pixel check every visible light. Same picture, only for comparing speed"},
            {"model_detail", "When far away models switch to simpler versions, for the camera. full never does and draws every triangle, slow in big scenes. The others allow a difference of 0.5, 1 or 2 pixels. Default normal. The light probes have their own, probe_detail"},
            {"far_detail", "How fine the far versions of cells that are not loaded are. full is as fine as model_detail asks for, the others allow 2, 4 or 8 times the difference: less video memory, rough edges in the distance. Default full. world_get shows how much memory they take"},
            {"max_fps", "0 is unlimited"},
            {"shadows", "Sun shadows on or off"},
            {"shadow_resolution", "Pixels per cascade side"},
            {"shadow_detail", "Like model_detail, for the shadows of the sun and of lamps, measured in pixels of the shadow picture. Default normal"},
            {"shadow_distance", "Metres"},
            {"shadow_normal_bias", "Texels"},
            {"shadow_filter_radius", "Texels"},
            {"soft_sun_shadows", "The farther away the thing that casts a sun shadow, the softer the edge. How soft depends on sun_disk_size of the sky. Needs shadows, a sun that casts shadows and a perspective camera. Default false"},
            {"soft_sun_shadow_quality", "Places looked at in the shadow map for every pixel in a soft edge: 24, 48 or 96. Default high"},
            {"contact_shadows", "Fine sun shadows right where things touch, where the normal sun shadow is too coarse. Only what is on the screen casts them. Needs shadows, a sun that casts shadows and a perspective camera. Default false"},
            {"contact_shadow_quality", "Places looked at on the way to the sun, for every pixel: at most 16, 32 or 64. Default high"},
            {"contact_shadow_length", "Metres, how long a contact shadow can get. Default 0.3"},
            {"fog_quality", "How fine the light in the fog is worked out. Lower is faster and needs less video memory, sun rays and lamp cones get softer edges. Only matters in a scene with a Fog, fog_set adds one. Default high"},
            {"wind_shadow_quality", "How often the shadows of lamps, and of the sun in the fog, are drawn again while plants move in the wind or a material moves its holes with Time: every fourth frame, every second or every frame. Costs nothing when nothing moves. Default high"},
            {"local_shadows", "Shadows of spot and point lights on or off"},
            {"local_shadow_resolution", "Pixels per tile side. 32 tiles are shared: a spot takes 1, a point light 6. Video memory: 32, 128 or 512 MB"},
            {"probes", "Default true. Off hides the light probes of every scene. They only work in a scene with a Light Probes component, light_probes_set adds one and holds spacing, detail and strengths. editor_status shows how many are ready"},
            {"probe_detail", "Like model_detail, for the pictures the light probes take of their surroundings, measured in pixels of those small pictures. full draws every triangle, the light looks nearly the same and big scenes take very long to fill. Default normal. A change fills the light probes again. How many pixels the pictures have is detail in light_probes_set"},
            {"probe_area_width", "Metres around the camera, both ways. At most 64 probes a side and 16384 in all"},
            {"probe_area_height", "Metres around the camera, up and down"},
            {"probe_coarse_grid", "A second probe grid around the first, 4 times as wide and high with 4 times the spacing. It lights what the first does not reach or has not looked at yet. Default true, doubles the number of probes"},
            {"probe_looks", "The most probes that take new pictures in one frame. The slow part. Fewer are taken when the GPU needs more than 8 ms for them and more than a third of the time of everything else in the frame"},
            {"probe_relights", "Probes that work out their light again each frame. The cheap part"},
            {"probe_picture_memory", "Megabytes of main memory for the pictures of places the camera has been, so coming back needs no new looks. Default 1024, 0 means off"},
            {"probe_rest", "Probes stop taking pictures once all are up to date and start again when an object or material changes. Light is still worked out every frame. Default true"},
            {"probe_many_bounces", "Light goes on from wall to wall. Default true. Off means sun, lamps and glow bounce once"},
            {"probe_reflections", "Shiny things softly reflect the room around them. Default true. Off means they reflect only the sky, so metal is black in rooms"},
            {"show_probes", "Draws every probe as a ball in its own light. Red is inside a wall and off, blue has not looked yet"},
            {"compile_shaders_at_start", "Only for the finished game, the editor does not change. true makes the shaders of the first scene while it loads, the default. false makes every shader when it is needed for the first time"},
            {"shader_not_ready", "What happens in Play and in the finished game when an object needs a shader that is not ready. wait stops the picture until it is ready, the default. show_later goes on and the object appears when it is ready. In both cases log_read shows a warning with the name of the material. Counts from the next Play. While editing the editor always shows objects later"},
            {"world_distance", "Percent of the load distance of the scene that Play and the finished game use, default 100. world_get shows the load distance. Does nothing in a scene that loads everything"},
            {"world_not_ready", "What happens in Play and in the finished game when the camera gets to a place whose objects are not loaded yet. wait stops the game and the picture until the objects close to the camera are there, the default. show_later goes on and the objects appear when they are loaded"}
        };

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
            .description = "Change rendering and display settings of the editor until it closes. Nothing is saved to a settings file. Every argument is optional. Numbers outside their range are clamped. Returns all settings.",
            .inputSchema = nlohmann::json{{"type", "object"}, {"properties", describeArguments(k_notes)}}.dump(),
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
