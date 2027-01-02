#include "engine/settings/setting.hpp"

#include "engine/settings/setting_levels.hpp"

#include <algorithm>
#include <format>
#include <stdexcept>

namespace vlx::engine
{
    const std::vector<SettingSection>& getSettingSections()
    {
        using Occlusion = AmbientOcclusionSettings;
        using Contact = ContactShadowSettings;
        using Mirrors = ReflectionSettings;
        using Local = LocalExposureSettings;

        static const std::vector<std::string> k_qualities{"low", "medium", "high"};
        static const std::vector<std::string> k_details{"full", "high", "normal", "low"};

        static const std::vector<SettingSection> k_sections
        {
            {"Window", SettingScope::Game, "",
            {
                Setting::options("window_mode", {"fullscreen", "window"}, [](auto& s) -> auto& { return s.window.mode; }, "How the game opens. fullscreen fills the whole screen in the resolution of the screen."),
                Setting::size("resolution", 320, 16384, [](auto& s) -> auto& { return s.window.resolution; }, "Size of the window in pixels, only for window_mode = window. Never larger than the screen. For fewer pixels in fullscreen use render_scale or upscaling.")
            }},
            {"Display", SettingScope::Everywhere, "",
            {
                Setting::toggle("vsync", [](auto& s) -> auto& { return s.vsync; }, "Waits for the monitor before a picture is shown: no tearing."),
                Setting::range("max_fps", 0.0f, 1000.0f, [](auto& s) -> auto& { return s.maxFps; }, "Most pictures per second, 0 = no limit.")
            }},
            {"Graphics card", SettingScope::Person, "",
            {
                Setting::text("gpu", [](auto& s) -> auto& { return s.gpu; }, "The graphics card that draws the picture, auto = the fastest one.")
            }},
            {"Quality", SettingScope::Everywhere, "",
            {
                Setting::level(std::string(SettingLevels::k_overall), "Sets upscaling, render_scale and all the levels below at once. low also switches off soft sun shadows, contact shadows, bounced light and reflections."),
                Setting::level("detail_level", "Everything in [Detail]."),
                Setting::level("shadow_level", "Everything in [Shadows]."),
                Setting::level("light_level", "Everything in [Light] and [Light probes]."),
                Setting::level("reflection_level", "Everything in [Reflections]."),
                Setting::level("sky_level", "Everything in [Sky and fog].")
            }},
            {"Picture", SettingScope::Everywhere, "",
            {
                Setting::options("upscaling", {"off", "quality", "balanced", "performance"}, [](auto& s) -> auto& { return s.upscaling; }, "Draws fewer pixels and builds the full picture from them. performance is the fastest."),
                Setting::options("upscaler", {"fsr", "dlss"}, [](auto& s) -> auto& { return s.upscalingMethod; }, "What builds the full picture. fsr works on every graphics card, dlss needs an NVIDIA RTX card."),
                Setting::range("render_scale", 25.0f, 100.0f, [](auto& s) -> auto& { return s.renderScale; }, "Percent of the resolution. Less is faster and blurrier, also together with upscaling."),
                Setting::options("anti_aliasing", {"off", "fxaa", "taa"}, [](auto& s) -> auto& { return s.antiAliasing; }, "Smooths the stairs on edges. fxaa is fast, taa is the smoothest. Not used with upscaling."),
                Setting::range("sharpness", 0.0f, 1.0f, [](auto& s) -> auto& { return s.sharpness; }, "Makes the picture crisp again after taa or upscaling."),
                Setting::toggle("bloom", [](auto& s) -> auto& { return s.bloom.enabled; }, "Bright things get a soft glow around them.")
            }},
            {"Detail", SettingScope::Everywhere, "detail_level",
            {
                Setting::options("model_detail", k_details, [](auto& s) -> auto& { return s.modelDetail; }, "When far away models switch to simpler versions. full = never, slow in big scenes."),
                Setting::options("far_detail", k_details, [](auto& s) -> auto& { return s.farDetail; }, "How fine the distance of a big world is, where only simple versions of the objects are loaded. full = as fine as model_detail asks for. Every step lower is twice as rough and needs less video memory."),
                Setting::options("texture_quality", k_details, [](auto& s) -> auto& { return s.textureQuality; }, "Largest textures: high = 2048 pixels, normal = 1024, low = 512, full = no limit. Lower needs less video memory."),
                Setting::toggle("texture_streaming", [](auto& s) -> auto& { return s.textureStreaming.enabled; }, "Loads only the detail of a texture that can be seen from where the camera is. off = everything stays loaded."),
                Setting::range("texture_memory", 0.0f, 65536.0f, [](auto& s) -> auto& { return s.textureStreaming.memoryMegabytes; }, "Most MB of video memory for textures with texture_streaming, 0 = as much as is free."),
                Setting::range("world_distance", WorldLoadingSettings::k_minPercent, 100.0f, [](auto& s) -> auto& { return s.world.distancePercent; }, "Percent of the load distance of a scene that is used while playing. Less = less memory and faster, but far objects are missing.")
            }},
            {"Shadows", SettingScope::Everywhere, "shadow_level",
            {
                Setting::toggle("shadows", [](auto& s) -> auto& { return s.shadows.enabled; }, "Shadows of the sun."),
                Setting::oneOf("shadow_resolution", {512, 1024, 2048, 4096}, [](auto& s) -> auto& { return s.shadows.resolution; }, "Size of the shadow pictures of the sun, bigger = sharper edges."),
                Setting::options("shadow_detail", k_details, [](auto& s) -> auto& { return s.shadows.detail; }, "Like model_detail, for what is drawn into the shadows."),
                Setting::range("shadow_distance", 1.0f, 2000.0f, [](auto& s) -> auto& { return s.shadows.distance; }, "Metres. Things farther away have no sun shadow."),
                Setting::toggle("soft_sun_shadows", [](auto& s) -> auto& { return s.shadows.softSun; }, "Sun shadows get softer the farther away the thing is that casts them."),
                Setting::options("soft_sun_shadow_quality", k_qualities, [](auto& s) -> auto& { return s.shadows.softSunQuality; }, "How clean the soft edges are."),
                Setting::toggle("contact_shadows", [](auto& s) -> auto& { return s.contactShadows.enabled; }, "Fine sun shadows right where things touch."),
                Setting::options("contact_shadow_quality", k_qualities, [](auto& s) -> auto& { return s.contactShadows.quality; }, "How fine the contact shadows are."),
                Setting::toggle("local_shadows", [](auto& s) -> auto& { return s.shadows.localLights; }, "Shadows of lamps."),
                Setting::oneOf("local_shadow_resolution", {512, 1024, 2048}, [](auto& s) -> auto& { return s.shadows.localResolution; }, "Size of the shadow pictures of lamps. They take 32, 128 or 512 MB of video memory."),
                Setting::options("wind_shadow_quality", k_qualities, [](auto& s) -> auto& { return s.shadows.windQuality; }, "How often lamp shadows are drawn again while plants or the holes of a material move in them.")
            }},
            {"Light", SettingScope::Everywhere, "light_level",
            {
                Setting::toggle("ambient_occlusion", [](auto& s) -> auto& { return s.ambientOcclusion.enabled; }, "Darkens corners, gaps and the ground under things."),
                Setting::options("ambient_occlusion_quality", k_qualities, [](auto& s) -> auto& { return s.ambientOcclusion.quality; }, "How clean that shade is."),
                Setting::toggle("bounced_light", [](auto& s) -> auto& { return s.bouncedLight.enabled; }, "Things that are close together light and colour each other."),
                Setting::options("bounced_light_quality", k_qualities, [](auto& s) -> auto& { return s.bouncedLight.quality; }, "How fine the bounced light is.")
            }},
            {"Light probes", SettingScope::Everywhere, "light_level",
            {
                Setting::toggle("probes", [](auto& s) -> auto& { return s.probes.enabled; }, "Light that bounces through rooms, in scenes with a Light Probes component."),
                Setting::options("probe_detail", k_details, [](auto& s) -> auto& { return s.probes.detail; }, "Like model_detail, for the small pictures the probes take of their surroundings."),
                Setting::range("probe_area_width", 2.0f, 512.0f, [](auto& s) -> auto& { return s.probes.areaWidth; }, "Metres around the camera that have probes."),
                Setting::range("probe_area_height", 2.0f, 256.0f, [](auto& s) -> auto& { return s.probes.areaHeight; }, "Metres up and down that have probes."),
                Setting::toggle("probe_coarse_grid", [](auto& s) -> auto& { return s.probes.coarseGrid; }, "A second set of probes that reaches 4 times as far."),
                Setting::range("probe_looks", 1.0f, 64.0f, [](auto& s) -> auto& { return s.probes.looksPerFrame; }, "Most probes that take new pictures in one frame. The slow part."),
                Setting::range("probe_relights", 1.0f, 4096.0f, [](auto& s) -> auto& { return s.probes.relightsPerFrame; }, "Probes that work out their light again in every frame."),
                Setting::range("probe_picture_memory", 0.0f, 16384.0f, [](auto& s) -> auto& { return s.probes.cacheMegabytes; }, "MB of main memory for saved light around the camera and places it has been, 0 = off."),
                Setting::toggle("probe_rest", [](auto& s) -> auto& { return s.probes.restWhenStill; }, "Probes stop taking pictures while nothing changes."),
                Setting::toggle("probe_many_bounces", [](auto& s) -> auto& { return s.probes.manyBounces; }, "Light goes on from wall to wall."),
                Setting::toggle("probe_reflections", [](auto& s) -> auto& { return s.probes.reflections; }, "Shiny things softly reflect the room around them.")
            }},
            {"Reflections", SettingScope::Everywhere, "reflection_level",
            {
                Setting::toggle("reflections", [](auto& s) -> auto& { return s.reflections.enabled; }, "Shiny surfaces mirror what is on the screen."),
                Setting::options("reflection_quality", k_qualities, [](auto& s) -> auto& { return s.reflections.quality; }, "How fine the mirrored picture is."),
                Setting::range("reflection_roughness_limit", Mirrors::k_minRoughnessLimit, Mirrors::k_maxRoughnessLimit, [](auto& s) -> auto& { return s.reflections.roughnessLimit; }, "Rougher surfaces do not mirror. 1 = every surface mirrors, slow.")
            }},
            {"Sky and fog", SettingScope::Everywhere, "sky_level",
            {
                Setting::options("cloud_quality", k_qualities, [](auto& s) -> auto& { return s.sky.cloudQuality; }, "How fine the clouds are."),
                Setting::options("fog_quality", k_qualities, [](auto& s) -> auto& { return s.fog.quality; }, "How fine the light in the fog is."),
                Setting::toggle("aerial_perspective", [](auto& s) -> auto& { return s.sky.aerialPerspective; }, "Far things fade into the colour of the air.")
            }},
            {"Look", SettingScope::Project, "",
            {
                Setting::toggle("auto_exposure", [](auto& s) -> auto& { return s.autoExposure.enabled; }, "The camera adapts to the brightness of the picture, like an eye."),
                Setting::range("exposure", -6.0f, 18.0f, [](auto& s) -> auto& { return s.exposure; }, "Brightness of the camera while auto_exposure is off, higher = darker."),
                Setting::range("exposure_compensation", -5.0f, 5.0f, [](auto& s) -> auto& { return s.autoExposure.compensation; }, "Added to what auto_exposure picks, 1 = twice as bright."),
                Setting::range("exposure_min", -6.0f, 18.0f, [](auto& s) -> auto& { return s.autoExposure.minimum; }, "auto_exposure does not go below this, so dark places stay dark."),
                Setting::range("exposure_max", -6.0f, 18.0f, [](auto& s) -> auto& { return s.autoExposure.maximum; }, "auto_exposure does not go above this. Never below exposure_min."),
                Setting::range("exposure_speed", 0.1f, 20.0f, [](auto& s) -> auto& { return s.autoExposure.speed; }, "How fast auto_exposure adapts, 3 = about a second."),
                Setting::range("local_exposure_highlight_contrast", 0.0f, 1.0f, [](auto& s) -> auto& { return s.localExposure.highlightContrast; }, "Below 1, bright areas get calmer, like the street behind a window. 1 = off."),
                Setting::range("local_exposure_shadow_contrast", 0.0f, 1.0f, [](auto& s) -> auto& { return s.localExposure.shadowContrast; }, "Below 1, dark areas get brighter, like a room beside a sunny street. 1 = off."),
                Setting::range("local_exposure_detail_strength", 0.0f, Local::k_mostDetail, [](auto& s) -> auto& { return s.localExposure.detailStrength; }, "How strong small differences are, above 1 = crisper, below 1 = softer. 1 = off."),
                Setting::range("color_temperature", ColorGradingSettings::k_lowestTemperature, ColorGradingSettings::k_highestTemperature,[](auto& s) -> auto& { return s.colorGrading.temperature; }, "Higher = the picture gets warmer, more orange, lower = colder, more blue. 6500 = off."),
                Setting::range("color_tint", -1.0f, 1.0f, [](auto& s) -> auto& { return s.colorGrading.tint; }, "Above 0 = the picture gets more pink, below 0 = more green. 0 = off."),
                Setting::range("color_contrast", 0.0f, 2.0f, [](auto& s) -> auto& { return s.colorGrading.contrast; }, "Above 1 = bright gets brighter and dark gets darker, below 1 = flatter. 1 = off."),
                Setting::range("color_saturation", 0.0f, 2.0f, [](auto& s) -> auto& { return s.colorGrading.saturation; }, "How strong colours are. 0 = black and white, 1 = off."),
                Setting::color("color_shadows", [](auto& s) -> auto& { return s.colorGrading.shadows.color; }, "Colours the dark parts of the picture. It does not change how bright they are. #ffffff = off."),
                Setting::range("color_shadows_brightness", 0.0f, 2.0f, [](auto& s) -> auto& { return s.colorGrading.shadows.brightness; }, "How bright the dark parts are. 0 = black, 2 = twice as bright, 1 = off."),
                Setting::range("color_shadows_saturation", 0.0f, 2.0f, [](auto& s) -> auto& { return s.colorGrading.shadows.saturation; }, "How strong colours are in the dark parts. 0 = black and white, 1 = off."),
                Setting::color("color_midtones", [](auto& s) -> auto& { return s.colorGrading.midtones.color; }, "Colours the parts that are neither dark nor bright. It does not change how bright they are. #ffffff = off."),
                Setting::range("color_midtones_brightness", 0.0f, 2.0f, [](auto& s) -> auto& { return s.colorGrading.midtones.brightness; }, "How bright the parts in between are. 0 = black, 2 = twice as bright, 1 = off."),
                Setting::range("color_midtones_saturation", 0.0f, 2.0f, [](auto& s) -> auto& { return s.colorGrading.midtones.saturation; }, "How strong colours are in the parts in between. 0 = black and white, 1 = off."),
                Setting::color("color_highlights", [](auto& s) -> auto& { return s.colorGrading.highlights.color; }, "Colours the bright parts of the picture. It does not change how bright they are. #ffffff = off."),
                Setting::range("color_highlights_brightness", 0.0f, 2.0f, [](auto& s) -> auto& { return s.colorGrading.highlights.brightness; }, "How bright the bright parts are. 0 = black, 2 = twice as bright, 1 = off."),
                Setting::range("color_highlights_saturation", 0.0f, 2.0f, [](auto& s) -> auto& { return s.colorGrading.highlights.saturation; }, "How strong colours are in the bright parts. 0 = black and white, 1 = off."),
                Setting::options("tonemap", {"agx", "pbr_neutral", "clamp"}, [](auto& s) -> auto& { return s.tonemapCurve; }, "How very bright colours are brought onto the screen."),
                Setting::range("ambient", 0.0f, 100000.0f, [](auto& s) -> auto& { return s.ambient; }, "Even light on every surface, in lux. Fake light, 0 = off."),
                Setting::range("emissive_strength", 0.0f, 100.0f, [](auto& s) -> auto& { return s.emissiveStrength; }, "Multiplies the glow of every glowing material."),
                Setting::range("bloom_strength", 0.0f, 0.5f, [](auto& s) -> auto& { return s.bloom.strength; }, "How strong the glow around bright things is."),
                Setting::range("bloom_radius", 0.0f, 1.0f, [](auto& s) -> auto& { return s.bloom.radius; }, "How wide that glow is."),
                Setting::range("ambient_occlusion_strength", 0.0f, Occlusion::k_maxStrength, [](auto& s) -> auto& { return s.ambientOcclusion.strength; }, "How dark corners get, 1 = as in reality."),
                Setting::range("ambient_occlusion_radius", Occlusion::k_minRadius, Occlusion::k_maxRadius, [](auto& s) -> auto& { return s.ambientOcclusion.radius; }, "Metres, how far away things can still darken a surface."),
                Setting::range("shadow_split_lambda", 0.0f, 1.0f, [](auto& s) -> auto& { return s.shadows.splitLambda; }, "0 = shadow detail is spread evenly over the distance, 1 = most of it close to the camera."),
                Setting::range("shadow_normal_bias", 0.0f, 10.0f, [](auto& s) -> auto& { return s.shadows.normalBias; }, "Lifts shadows off the surface so that no stripes appear."),
                Setting::range("shadow_filter_radius", 0.0f, 4.0f, [](auto& s) -> auto& { return s.shadows.filterRadius; }, "How wide the edge of a shadow is blurred."),
                Setting::range("contact_shadow_length", Contact::k_minLength, Contact::k_maxLength, [](auto& s) -> auto& { return s.contactShadows.length; }, "Metres, how long a contact shadow can get.")
            }},
            {"Shaders", SettingScope::Project, "",
            {
                Setting::toggle("compile_shaders_at_start", [](auto& s) -> auto& { return s.shaders.compileAtStart; }, "The finished game makes the shaders of its first scene while it loads and keeps them on the computer. off = every shader is made when it is needed for the first time."),
                Setting::options("shader_not_ready", {"wait", "show_later"}, [](auto& s) -> auto& { return s.shaders.whenMissing; }, "What happens when an object needs a shader that is not ready while playing. wait = the picture stops until it is ready. show_later = the game goes on and the object appears when it is ready.")
            }},
            {"World", SettingScope::Project, "",
            {
                Setting::options("world_not_ready", {"wait", "show_later"}, [](auto& s) -> auto& { return s.world.whenMissing; }, "What happens while playing when the objects close to the camera are not loaded yet. wait = the game and its picture stop until they are there. show_later = the game goes on and they appear when they are loaded.")
            }},
            {"Scripts", SettingScope::Editor, "",
            {
                Setting::options("code_editor", {"auto", "vscode", "system"}, [](auto& s) -> auto& { return s.codeEditor; }, "The program that opens scripts. auto = VS Code if it is installed, otherwise like system. system = the program this computer uses for .cpp files.")
            }}
        };

        return k_sections;
    }

    const SettingSection* findSettingSection(std::string_view settingName)
    {
        for(const SettingSection& section : getSettingSections())
            if(std::ranges::find(section.settings, settingName, &Setting::getName) != section.settings.end())
                return &section;

        return nullptr;
    }

    const Setting* findSetting(std::string_view name)
    {
        const SettingSection* section = findSettingSection(name);
        return section ? &*std::ranges::find(section->settings, name, &Setting::getName) : nullptr;
    }

    const Setting& getSetting(std::string_view name)
    {
        if(const Setting* setting = findSetting(name))
            return *setting;

        throw std::out_of_range(std::format("There is no setting \"{}\"", name));
    }
} //namespace vlx::engine
