#ifndef VLX_EDITOR_EDITOR_SETTINGS_HPP
#define VLX_EDITOR_EDITOR_SETTINGS_HPP

#include "engine/scene_renderer.hpp"
#include "engine/settings/settings.hpp"

namespace vlx::editor
{
    struct EditorSettings : engine::Settings
    {
        float translateSnap{0.5f};
        float rotateSnap{15.0f};
        float scaleSnap{0.1f};
        engine::DebugView debugView{engine::DebugView::Lit};
        bool lightClustering{true};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_EDITOR_SETTINGS_HPP
