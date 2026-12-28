#ifndef VLX_EDITOR_EDITOR_SETTINGS_HPP
#define VLX_EDITOR_EDITOR_SETTINGS_HPP

#include "engine/ambient_occlusion_settings.hpp"
#include "engine/anti_aliasing.hpp"
#include "engine/auto_exposure.hpp"
#include "engine/bloom.hpp"
#include "engine/bounced_light_settings.hpp"
#include "engine/contact_shadow_settings.hpp"
#include "engine/detail_level.hpp"
#include "engine/fog_settings.hpp"
#include "engine/reflection_settings.hpp"
#include "engine/scene_renderer.hpp"
#include "engine/sky_renderer.hpp"
#include "engine/tonemapper.hpp"
#include "engine/upscaler.hpp"

#include <string>

namespace vlx::editor
{
    struct EditorSettings
    {
        bool vsync{true};
        int maxFps{0};
        std::string gpu;
        float translateSnap{0.5f};
        float rotateSnap{15.0f};
        float scaleSnap{0.1f};
        float exposure{15.0f};
        engine::AutoExposureSettings autoExposure;
        float ambient{0.0f};
        float emissiveStrength{1.0f};
        engine::TonemapCurve tonemapCurve{engine::TonemapCurve::AgX};
        engine::AntiAliasing antiAliasing{engine::AntiAliasing::Fxaa};
        engine::Upscaling upscaling{engine::Upscaling::Off};
        engine::UpscalingMethod upscalingMethod{engine::UpscalingMethod::Fsr};
        float sharpness{0.3f};
        engine::DebugView debugView{engine::DebugView::Lit};
        bool lightClustering{true};
        engine::DetailLevel modelDetail{engine::DetailLevel::Normal};
        engine::ShadowSettings shadows;
        engine::ContactShadowSettings contactShadows;
        engine::ProbeSettings probes;
        engine::AmbientOcclusionSettings ambientOcclusion;
        engine::ReflectionSettings reflections;
        engine::BouncedLightSettings bouncedLight;
        engine::FogSettings fog;
        engine::SkySettings sky;
        engine::BloomSettings bloom;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_SETTINGS_HPP
