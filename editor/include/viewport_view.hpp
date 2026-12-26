#ifndef VLX_EDITOR_VIEWPORT_VIEW_HPP
#define VLX_EDITOR_VIEWPORT_VIEW_HPP

#include "editor_settings.hpp"
#include "gizmo.hpp"
#include "history/history.hpp"
#include "scene_selection.hpp"

#include "engine/camera.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/ui/widget.hpp"

#include <cstdint>
#include <functional>
#include <optional>

namespace vlx::editor
{
    class ViewportView : public ui::Widget
    {
    public:
        ViewportView(graph::RenderGraph& renderGraph, float scale, SceneSelection& selection, history::History& history, const EditorSettings& settings);

        void setTarget(graph::TargetHandle target);
        void setFixedSize(std::optional<gpu::Extent2D> size);
        void setCamera(const engine::Camera* camera);

        void update();

        bool isHovered() const;
        Gizmo& getGizmo();

        std::function<void(uint32_t x, uint32_t y, bool focuses)> onPicked;

    protected:
        void onLayout() override;
        void onDraw(ui::Canvas& canvas) override;

        bool acceptsFocus() const override;
        bool acceptsTabFocus() const override;

        void onMouseEnter() override;
        void onMouseLeave() override;
        void onMouseMove(math::Vec2 position) override;
        void onMousePress(math::Vec2 position) override;
        void onMouseRelease(bool inside) override;
        void onDoubleClick(math::Vec2 position) override;

    private:
        struct Picture
        {
            math::Vec2 position{0.0f};
            math::Vec2 size{0.0f};
        };

        Picture getPicture() const;
        void pick(math::Vec2 position);

        graph::RenderGraph& m_renderGraph;
        graph::TargetHandle m_target;
        std::optional<gpu::Extent2D> m_fixedSize;
        float m_scale{1.0f};
        Gizmo m_gizmo;

        math::Vec2 m_mouse{0.0f};
        math::Vec2 m_pressPosition{0.0f};
        bool m_hovered{false};
        bool m_canPick{false};
        bool m_doubleClicked{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_VIEWPORT_VIEW_HPP
