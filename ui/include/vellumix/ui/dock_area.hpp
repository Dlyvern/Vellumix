#ifndef VLX_UI_DOCK_AREA_HPP
#define VLX_UI_DOCK_AREA_HPP

#include "dock_panel.hpp"
#include "dock_side.hpp"
#include "widget.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::ui
{
    class DockLayout;
    struct DockNode;

    class DockArea : public Widget
    {
    public:
        DockArea();
        ~DockArea() override;

        DockPanel& addPanel(std::string title);
        DockPanel& addPanel(std::string title, DockSide side);
        DockPanel& addPanel(std::string title, DockSide side, DockPanel& neighbour);
        void movePanel(DockPanel& panel, DockSide side);
        void movePanel(DockPanel& panel, DockSide side, DockPanel& neighbour);

        std::string saveLayout() const;
        bool loadLayout(std::string_view text);

        DockPanel* findPanel(std::string_view name) const;
        const std::vector<DockPanel*>& getPanels() const;

        std::function<void()> onChanged;

    protected:
        math::Vec2 measure() const override;
        void onLayout() override;
        void onDraw(Canvas& canvas) override;
        void onMouseMove(math::Vec2 position) override;
        void onMouseLeave() override;
        void onMousePress(math::Vec2 position) override;
        void onMouseRelease(bool inside) override;
        bool keepsFocus() const override;

        std::optional<DragData> onDragStart(math::Vec2 position) override;
        void onDragEnd(bool dropped) override;
        bool onDragOver(const DragData& data, math::Vec2 position) override;
        void onDragLeave() override;
        void onDrop(const DragData& data, math::Vec2 position) override;

    private:
        friend class DockPanel;
        class Highlight;

        struct Tab
        {
            DockPanel* panel{nullptr};
            math::Vec2 position{0.0f};
            float width{0.0f};
        };

        struct Place
        {
            DockNode* target{nullptr};
            DockSide side{DockSide::Center};
            const DockPanel* before{nullptr};
            math::Vec2 position{0.0f};
            math::Vec2 size{0.0f};
        };

        DockPanel& createPanel(std::string title, DockSide side, DockNode* target);
        void insert(DockPanel& panel, DockSide side, DockNode* target);
        void move(DockPanel& panel, const Place& place);
        void open(DockPanel& panel);
        void close(DockPanel& panel);
        void closeByUser(DockPanel& panel);
        void forget(DockPanel& panel);
        void showChanges();
        void reportChange();

        std::vector<Tab> getTabs(const DockNode& group) const;
        std::optional<Tab> findTab(math::Vec2 point) const;
        DockNode* findGroupAt(math::Vec2 point) const;
        std::optional<Place> findPlace(math::Vec2 point) const;
        std::string getTabText(const Tab& tab) const;
        static bool hitsCloseButton(const Tab& tab, math::Vec2 point);
        void drawTab(Canvas& canvas, const Tab& tab, const DockNode& group) const;

        std::unique_ptr<DockLayout> m_layout;
        std::vector<DockPanel*> m_panels;
        std::optional<math::Vec2> m_mouse;
        std::optional<Place> m_place;
        Highlight* m_highlight{nullptr};
        DockPanel* m_draggedPanel{nullptr};
        DockPanel* m_closingPanel{nullptr};
        DockNode* m_draggedSplit{nullptr};
        float m_grab{0.0f};
        bool m_resized{false};
    };
} //namespace vlx::ui

#endif //VLX_UI_DOCK_AREA_HPP
