#ifndef VLX_EDITOR_PREFERENCES_VIEW_HPP
#define VLX_EDITOR_PREFERENCES_VIEW_HPP

#include "editor_settings.hpp"
#include "property_list.hpp"

#include "engine/scene_renderer.hpp"

#include "vellumix/gpu/swapchain.hpp"
#include "vellumix/ui/scroll_area.hpp"
#include "vellumix/ui/widget.hpp"

#include <functional>
#include <string>
#include <vector>

namespace vlx::editor
{
    class PreferencesView : public ui::Widget
    {
    public:
        PreferencesView(EditorSettings& settings, const gpu::Swapchain& swapchain);

        void setSceneRenderer(const engine::SceneRenderer* sceneRenderer);
        void update();

        std::function<void()> onDisplayChanged;

    private:
        PropertyList& addSection(std::string title);
        void addDisplay();
        void addRendering();
        void addSky();
        void addBloom();
        void addShadows();
        void addAmbientOcclusion();
        void addLightProbes();

        void reportDisplay() const;
        engine::SceneRenderer::Stats getStats() const;
        std::string describeProbes() const;
        std::string describeProbeCache() const;

        EditorSettings& m_settings;
        const gpu::Swapchain& m_swapchain;
        const engine::SceneRenderer* m_sceneRenderer{nullptr};
        ui::ScrollArea* m_area{nullptr};
        std::vector<PropertyList*> m_lists;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_PREFERENCES_VIEW_HPP
