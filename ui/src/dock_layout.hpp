#ifndef VLX_UI_DOCK_LAYOUT_HPP
#define VLX_UI_DOCK_LAYOUT_HPP

#include "vellumix/ui/dock_side.hpp"
#include "vellumix/ui/layout.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::ui
{
    class DockPanel;

    struct DockTab
    {
        DockPanel* panel{nullptr};
        bool open{true};
    };

    struct DockNode
    {
        DockNode* parent{nullptr};
        float size{0.0f};
        math::Vec2 position{0.0f};
        math::Vec2 extent{0.0f};

        Direction direction{Direction::Row};
        std::unique_ptr<DockNode> first;
        std::unique_ptr<DockNode> second;

        std::vector<DockTab> tabs;
        DockPanel* current{nullptr};

        bool isSplit() const { return first != nullptr; }
        int getAxis() const { return direction == Direction::Row ? 0 : 1; }
    };

    class DockLayout
    {
    public:
        static constexpr float k_handleSize = 8.0f;

        void addTab(DockNode& group, DockTab tab, const DockPanel* before = nullptr);
        void addSide(DockNode* target, DockTab tab, DockSide side, float size, float targetSize);
        void remove(const DockPanel& panel);
        void setOpen(const DockPanel& panel, bool open);
        void setCurrent(DockPanel& panel);

        void arrange(math::Vec2 size);
        void resize(DockNode& split, float firstExtent);

        DockNode* getRoot() const;
        DockNode* getMainGroup() const;
        std::vector<DockNode*> getShownGroups() const;
        DockNode* findGroup(const DockPanel& panel) const;
        DockNode* findSplitAt(math::Vec2 point) const;
        bool isOpen(const DockPanel& panel) const;

        static math::Vec2 getHandlePosition(const DockNode& split);
        static math::Vec2 getHandleExtent(const DockNode& split);
        static bool hasMain(const DockNode& node);
        static bool isShown(const DockNode& node);

        std::string save() const;
        bool load(std::string_view text, const std::vector<DockPanel*>& panels);

    private:
        std::unique_ptr<DockNode>& getSlot(const DockNode& node);

        std::unique_ptr<DockNode> m_root;
    };
} //namespace vlx::ui

#endif //VLX_UI_DOCK_LAYOUT_HPP
