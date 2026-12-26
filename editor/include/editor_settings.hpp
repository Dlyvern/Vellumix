#ifndef VLX_EDITOR_EDITOR_SETTINGS_HPP
#define VLX_EDITOR_EDITOR_SETTINGS_HPP

#include "engine/ambient_occlusion_settings.hpp"
#include "engine/anti_aliasing.hpp"
#include "engine/auto_exposure.hpp"
#include "engine/bloom.hpp"
#include "engine/scene_renderer.hpp"
#include "engine/sky_renderer.hpp"
#include "engine/tonemapper.hpp"

namespace vlx::editor
{
    struct EditorSettings
    {
        bool vsync{true};
        int maxFps{0};
        float translateSnap{0.5f};
        float rotateSnap{15.0f};
        float scaleSnap{0.1f};
        float exposure{15.0f};
        engine::AutoExposureSettings autoExposure;
        float ambient{0.0f};
        float emissiveStrength{1.0f};
        engine::TonemapCurve tonemapCurve{engine::TonemapCurve::AgX};
        engine::AntiAliasing antiAliasing{engine::AntiAliasing::Fxaa};
        float sharpness{0.3f};
        engine::DebugView debugView{engine::DebugView::Lit};
        bool lightClustering{true};
        engine::ShadowSettings shadows;
        engine::ProbeSettings probes;
        engine::AmbientOcclusionSettings ambientOcclusion;
        engine::SkySettings sky;
        engine::BloomSettings bloom;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_SETTINGS_HPP
