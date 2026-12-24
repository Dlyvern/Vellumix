#ifndef VLX_EDITOR_EDITOR_SETTINGS_HPP
#define VLX_EDITOR_EDITOR_SETTINGS_HPP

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
        float ambient{1.0f};
        engine::TonemapCurve tonemapCurve{engine::TonemapCurve::AgX};
        engine::DebugView debugView{engine::DebugView::Lit};
        bool lightClustering{true};
        engine::ShadowSettings shadows;
        engine::SkySettings sky;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_SETTINGS_HPP
