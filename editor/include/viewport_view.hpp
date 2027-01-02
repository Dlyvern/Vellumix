#ifndef VLX_EDITOR_VIEWPORT_VIEW_HPP
#define VLX_EDITOR_VIEWPORT_VIEW_HPP

#include "decal_placer.hpp"
#include "editor_settings.hpp"
#include "gizmo.hpp"
#include "history/history.hpp"
#include "loading_notice.hpp"
#include "scene_selection.hpp"
#include "volume_outline.hpp"

#include "engine/camera.hpp"
#include "vellumix/graph/render_graph.hpp"
#include "vellumix/ui/color.hpp"
#include "vellumix/ui/key_event.hpp"
#include "vellumix/ui/widget.hpp"

#include <cstdint>
#include <functional>
#include <optional>

namespace vlx::editor
{
    class ViewportView : public ui::Widget
    {
    public:
        ViewportView(graph::RenderGraph& renderGraph, float scale, SceneSelection& selection, history::History& history, DecalPlacer& decalPlacer, const EditorSettings& settings);

        void setTarget(graph::TargetHandle target);
        void setFixedSize(std::optional<gpu::Extent2D> size);
        void setCamera(const engine::Camera* camera);
        void setFrameColor(std::optional<ui::Color> color);
        void setGameInput(bool gameInput);
        void setEditable(bool editable);

        void update();

        bool isHovered() const;
        Gizmo& getGizmo();
        LoadingNotice& getLoadingNotice();

        std::function<void(uint32_t x, uint32_t y, bool focuses)> onPicked;
        std::function<bool(const ui::KeyEvent& event)> isEditorKey;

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
        bool onKeyPress(const ui::KeyEvent& event) override;

        bool onDragOver(const ui::DragData& data, math::Vec2 position) override;
        void onDragLeave() override;
        void onDrop(const ui::DragData& data, math::Vec2 position) override;

    private:
        struct Picture
        {
            math::Vec2 position{0.0f};
            math::Vec2 size{0.0f};
        };

        Picture getPicture() const;
        std::optional<math::Vec2> findPlace(math::Vec2 position) const;
        void placeLoadingNotice();
        void pick(math::Vec2 position);

        graph::RenderGraph& m_renderGraph;
        graph::TargetHandle m_target;
        std::optional<gpu::Extent2D> m_fixedSize;
        std::optional<ui::Color> m_frameColor;
        float m_scale{1.0f};
        DecalPlacer& m_decalPlacer;
        Gizmo m_gizmo;
        VolumeOutline m_volumeOutline;
        LoadingNotice* m_loadingNotice{nullptr};
        bool m_gameInput{false};
        bool m_editable{true};

        math::Vec2 m_mouse{0.0f};
        math::Vec2 m_pressPosition{0.0f};
        bool m_hovered{false};
        bool m_canPick{false};
        bool m_doubleClicked{false};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_VIEWPORT_VIEW_HPP
