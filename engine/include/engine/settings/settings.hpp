#ifndef VLX_ENGINE_SETTINGS_HPP
#define VLX_ENGINE_SETTINGS_HPP

#include "engine/ambient_occlusion_settings.hpp"
#include "engine/anti_aliasing.hpp"
#include "engine/auto_exposure.hpp"
#include "engine/bloom.hpp"
#include "engine/bounced_light_settings.hpp"
#include "engine/color_grading_settings.hpp"
#include "engine/contact_shadow_settings.hpp"
#include "engine/detail_level.hpp"
#include "engine/fog_settings.hpp"
#include "engine/local_exposure_settings.hpp"
#include "engine/probe_settings.hpp"
#include "engine/reflection_settings.hpp"
#include "engine/settings/code_editor.hpp"
#include "engine/shader_settings.hpp"
#include "engine/shadow_settings.hpp"
#include "engine/sky_renderer.hpp"
#include "engine/texture_streaming.hpp"
#include "engine/tonemapper.hpp"
#include "engine/upscaler.hpp"
#include "engine/window_settings.hpp"
#include "engine/world_loading_settings.hpp"

#include <string>

namespace vlx::engine
{
    struct Settings
    {
        WindowSettings window;
        bool vsync{true};
        int maxFps{0};
        std::string gpu;
        float exposure{15.0f};
        AutoExposureSettings autoExposure;
        LocalExposureSettings localExposure;
        ColorGradingSettings colorGrading;
        float ambient{0.0f};
        float emissiveStrength{1.0f};
        TonemapCurve tonemapCurve{TonemapCurve::AgX};
        AntiAliasing antiAliasing{AntiAliasing::Fxaa};
        Upscaling upscaling{Upscaling::Off};
        UpscalingMethod upscalingMethod{UpscalingMethod::Fsr};
        int renderScale{100};
        float sharpness{0.3f};
        DetailLevel modelDetail{DetailLevel::Normal};
        DetailLevel farDetail{DetailLevel::Full};
        DetailLevel textureQuality{DetailLevel::Full};
        TextureStreamingSettings textureStreaming;
        ShadowSettings shadows;
        ContactShadowSettings contactShadows;
        ProbeSettings probes;
        AmbientOcclusionSettings ambientOcclusion;
        ReflectionSettings reflections;
        BouncedLightSettings bouncedLight;
        FogSettings fog;
        SkySettings sky;
        BloomSettings bloom;
        ShaderSettings shaders;
        WorldLoadingSettings world;
        CodeEditor codeEditor{CodeEditor::Automatic};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SETTINGS_HPP
