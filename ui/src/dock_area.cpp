#include "vellumix/ui/dock_area.hpp"

#include "dock_layout.hpp"
#include "icons.hpp"
#include "shorten.hpp"

#include "vellumix/platform/input.hpp"
#include "vellumix/ui/action.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_tabHeight = 28.0f;
        constexpr float k_tabPadding = 12.0f;
        constexpr float k_tabGap = 2.0f;
        constexpr float k_tabAccent = 2.0f;
        constexpr float k_closeSize = 16.0f;
        constexpr float k_closeMargin = 6.0f;
        constexpr float k_minCloseTabWidth = 44.0f;

        constexpr float k_handleLine = 3.0f;
        constexpr float k_outerZone = 8.0f;
        constexpr float k_sideZone = 0.25f;
        constexpr float k_insertLine = 3.0f;
        constexpr uint8_t k_highlightAlpha = 60;
        constexpr math::Vec2 k_naturalSize(640.0f, 400.0f);

        struct PanelDrag {};

        int getAxis(DockSide side)
        {
            return side == DockSide::Left || side == DockSide::Right ? 0 : 1;
        }

        DockSide findSide(math::Vec2 point, math::Vec2 size, math::Vec2 zone)
        {
            const std::pair<float, DockSide> distances[] =
            {
                {point.x / zone.x, DockSide::Left},
                {(size.x - point.x) / zone.x, DockSide::Right},
                {point.y / zone.y, DockSide::Top},
                {(size.y - point.y) / zone.y, DockSide::Bottom}
            };

            const auto nearest = std::ranges::min_element(distances, {}, &std::pair<float, DockSide>::first);
            return nearest->first < 1.0f ? nearest->second : DockSide::Center;
        }

        float getSideSize(const DockPanel& panel, int axis, float extent)
        {
            const float current = panel.getSize()[axis];
            const float wanted = current > 0.0f ? current : panel.getPreferredSize()[axis];
            return std::round(std::min(wanted, std::max((extent - DockLayout::k_handleSize) * 0.5f, 0.0f)));
        }

        float findMaxTabWidth(std::vector<float> widths, float space)
        {
            std::ranges::sort(widths);

            for(size_t i = 0; i < widths.size(); ++i)
            {
                const float share = space / static_cast<float>(widths.size() - i);

                if(widths[i] > share)
                    return std::max(std::floor(share), 0.0f);

                space -= widths[i];
            }

            return widths.empty() ? 0.0f : widths.back();
        }
    } //namespace

    class DockArea::Highlight : public Widget
    {
    public:
        explicit Highlight(DockArea& area) : m_area(area)
        {
            setVisible(false);
        }

    protected:
        void onDraw(Canvas& canvas) override
        {
            if(!m_area.m_place)
                return;

            const Theme& theme = getTheme();
            const Place& place = *m_area.m_place;

            Color fill = theme.accent;
            fill.a = k_highlightAlpha;

            canvas.drawRect(place.position, place.size, fill, theme.radius);
            canvas.drawBorder(place.position, place.size, theme.accent, 1.0f, theme.radius);
        }

    private:
        DockArea& m_area;
    };

    DockArea::DockArea() : m_layout(std::make_unique<DockLayout>())
    {
        m_highlight = &add<Highlight>(*this);
    }

    DockArea::~DockArea()
    {
        for(DockPanel* panel : m_panels)
            panel->m_area = nullptr;
    }

    DockPanel& DockArea::addPanel(std::string title)
    {
        DockPanel& panel = createPanel(std::move(title), DockSide::Center, nullptr);
        panel.setMain(true);
        return panel;
    }

    DockPanel& DockArea::addPanel(std::string title, DockSide side)
    {
        return createPanel(std::move(title), side, nullptr);
    }

    DockPanel& DockArea::addPanel(std::string title, DockSide side, DockPanel& neighbour)
    {
        return createPanel(std::move(title), side, m_layout->findGroup(neighbour));
    }

    void DockArea::movePanel(DockPanel& panel, DockSide side)
    {
        move(panel, {nullptr, side});
        showChanges();
    }

    void DockArea::movePanel(DockPanel& panel, DockSide side, DockPanel& neighbour)
    {
        move(panel, {m_layout->findGroup(neighbour), side});
        showChanges();
    }

    std::string DockArea::saveLayout() const
    {
        return m_layout->save();
    }

    bool DockArea::loadLayout(std::string_view text)
    {
        std::vector<DockPanel*> savedPanels = m_panels;
        std::erase_if(savedPanels, [](const DockPanel* panel) { return panel->isTemporary(); });

        if(!m_layout->load(text, savedPanels))
            return false;

        for(DockPanel* panel : m_panels)
            if(!m_layout->findGroup(*panel))
                insert(*panel, panel->m_side, nullptr);

        showChanges();
        return true;
    }

    DockPanel* DockArea::findPanel(std::string_view name) const
    {
        const auto panel = std::ranges::find(m_panels, name, &DockPanel::getName);
        return panel == m_panels.end() ? nullptr : *panel;
    }

    const std::vector<DockPanel*>& DockArea::getPanels() const
    {
        return m_panels;
    }

    math::Vec2 DockArea::measure() const
    {
        return k_naturalSize;
    }

    void DockArea::onLayout()
    {
        m_layout->arrange(getSize());

        for(const DockNode* group : m_layout->getShownGroups())
        {
            const math::Vec2 size(group->extent.x, std::max(group->extent.y - k_tabHeight, 0.0f));
            place(*group->current, group->position + math::Vec2(0.0f, k_tabHeight), size);
        }

        place(*m_highlight, {}, getSize());
    }

    void DockArea::onDraw(Canvas& canvas)
    {
        for(const DockNode* group : m_layout->getShownGroups())
            for(const Tab& tab : getTabs(*group))
                drawTab(canvas, tab, *group);

        const DockNode* split = m_draggedSplit;

        if(!split && m_mouse)
            split = m_layout->findSplitAt(*m_mouse);

        if(!split)
            return;

        const int axis = split->getAxis();
        math::Vec2 position = DockLayout::getHandlePosition(*split);
        math::Vec2 size = DockLayout::getHandleExtent(*split);

        position[axis] += (size[axis] - k_handleLine) * 0.5f;
        size[axis] = k_handleLine;

        const Theme& theme = getTheme();
        canvas.drawRect(position, size, m_draggedSplit ? theme.accent : theme.borderHovered, k_handleLine * 0.5f);
    }

    void DockArea::onMouseMove(math::Vec2 position)
    {
        m_mouse = position;
        requestRedraw();

        if(m_draggedSplit)
        {
            const int axis = m_draggedSplit->getAxis();
            const float before = m_draggedSplit->first->extent[axis];
            const float wanted = position[axis] - m_grab - m_draggedSplit->position[axis];

            if(std::round(wanted) == before)
                return;

            m_layout->resize(*m_draggedSplit, wanted);
            m_layout->arrange(getSize());
            m_resized |= m_draggedSplit->first->extent[axis] != before;
            requestLayout();
            return;
        }

        platform::CursorShape cursor = platform::CursorShape::Arrow;

        if(const DockNode* split = m_layout->findSplitAt(position))
            cursor = split->direction == Direction::Row ? platform::CursorShape::ResizeHorizontal : platform::CursorShape::ResizeVertical;

        setCursor(cursor);

        const std::optional<Tab> tab = findTab(position);
        setTooltip(tab && getTabText(*tab) != tab->panel->getTitle() ? tab->panel->getTitle() : std::string());
    }

    void DockArea::onMouseLeave()
    {
        m_mouse.reset();
        setTooltip({});
        requestRedraw();
    }

    void DockArea::onMousePress(math::Vec2 position)
    {
        if(DockNode* split = m_layout->findSplitAt(position))
        {
            m_draggedSplit = split;
            m_grab = position[split->getAxis()] - DockLayout::getHandlePosition(*split)[split->getAxis()];
            m_resized = false;
            requestRedraw();
            return;
        }

        const std::optional<Tab> tab = findTab(position);

        if(tab && hitsCloseButton(*tab, position))
        {
            m_closingPanel = tab->panel;
            return;
        }

        const DockNode* group = findGroupAt(position);
        DockPanel* panel = tab ? tab->panel : group ? group->current : nullptr;

        if(!panel)
            return;

        if(!panel->isVisible())
        {
            m_layout->setCurrent(*panel);
            showChanges();
            reportChange();
        }

        if(!panel->containsFocus())
            panel->requestFocus();
    }

    void DockArea::onMouseRelease(bool inside)
    {
        const bool resized = std::exchange(m_draggedSplit, nullptr) && m_resized;
        DockPanel* closing = std::exchange(m_closingPanel, nullptr);
        requestRedraw();

        if(!inside)
            m_mouse.reset();

        if(resized)
            reportChange();

        if(!closing || !m_mouse)
            return;

        const std::optional<Tab> tab = findTab(*m_mouse);

        if(tab && tab->panel == closing && hitsCloseButton(*tab, *m_mouse))
            closeByUser(*closing);
    }

    bool DockArea::keepsFocus() const
    {
        return true;
    }

    std::optional<DragData> DockArea::onDragStart(math::Vec2 position)
    {
        const std::optional<Tab> tab = findTab(position);

        if(m_draggedSplit || m_closingPanel || !tab)
            return std::nullopt;

        m_draggedPanel = tab->panel;
        m_highlight->setVisible(true);
        m_highlight->raise();
        return DragData{PanelDrag{}, tab->panel->getTitle()};
    }

    void DockArea::onDragEnd(bool dropped)
    {
        m_draggedPanel = nullptr;
        m_place.reset();
        m_highlight->setVisible(false);
    }

    bool DockArea::onDragOver(const DragData& data, math::Vec2 position)
    {
        if(!m_draggedPanel || !data.get<PanelDrag>())
            return false;

        m_place = findPlace(position);
        return m_place.has_value();
    }

    void DockArea::onDragLeave()
    {
        m_place.reset();
        requestRedraw();
    }

    void DockArea::onDrop(const DragData& data, math::Vec2 position)
    {
        const std::optional<Place> place = findPlace(position);

        if(!m_draggedPanel || !place)
            return;

        DockPanel& panel = *m_draggedPanel;
        const std::string before = saveLayout();

        move(panel, *place);
        m_layout->setCurrent(panel);
        showChanges();

        if(!panel.containsFocus())
            panel.requestFocus();

        if(saveLayout() != before)
            reportChange();
    }

    DockPanel& DockArea::createPanel(std::string title, DockSide side, DockNode* target)
    {
        auto& panel = add<DockPanel>(*this, std::move(title), side);
        panel.m_toggleAction = &addAction(panel.getTitle());
        panel.m_toggleAction->onTriggered = [this, &panel]
        {
            if(panel.isVisible())
            {
                if(panel.isClosable())
                    closeByUser(panel);

                return;
            }

            open(panel);
            reportChange();
        };

        m_panels.push_back(&panel);
        insert(panel, side, target);
        showChanges();
        return panel;
    }

    void DockArea::insert(DockPanel& panel, DockSide side, DockNode* target)
    {
        if(side == DockSide::Center && !target)
            target = m_layout->getMainGroup();

        if(side == DockSide::Center && target)
        {
            m_layout->addTab(*target, {&panel});
            return;
        }

        m_layout->addSide(target, {&panel}, side, 0.0f, 0.0f);
    }

    void DockArea::move(DockPanel& panel, const Place& place)
    {
        DockNode* target = place.target;
        const bool isCenter = place.side == DockSide::Center;

        if(!target)
            target = isCenter ? m_layout->getMainGroup() : m_layout->getRoot();

        const DockNode* group = m_layout->findGroup(panel);

        if(place.before == &panel || (target == group && group->tabs.size() == 1))
            return;

        const DockTab tab{&panel, panel.isOpen()};

        if(isCenter)
        {
            m_layout->remove(panel);
            m_layout->addTab(*target, tab, place.before);
            return;
        }

        const int axis = getAxis(place.side);
        const float extentBefore = target->extent[axis];
        float size = getSideSize(panel, axis, extentBefore);

        m_layout->remove(panel);
        m_layout->arrange(getSize());

        if(!place.target)
            target = m_layout->getRoot();

        const float space = std::max(target->extent[axis] - DockLayout::k_handleSize, 0.0f);

        if(panel.isMain() && !DockLayout::hasMain(*target))
            size = space - std::min(extentBefore, space * 0.5f);

        m_layout->addSide(place.target, tab, place.side, size, space - size);
    }

    void DockArea::open(DockPanel& panel)
    {
        m_layout->setOpen(panel, true);
        m_layout->setCurrent(panel);
        showChanges();
    }

    void DockArea::close(DockPanel& panel)
    {
        const bool hadFocus = panel.containsFocus();
        const DockNode* group = m_layout->findGroup(panel);

        m_layout->setOpen(panel, false);
        showChanges();

        if(hadFocus && group->current)
            group->current->requestFocus();
    }

    void DockArea::closeByUser(DockPanel& panel)
    {
        if(panel.canClose && !panel.canClose())
            return;

        close(panel);

        if(panel.onClosed)
            panel.onClosed();

        reportChange();
    }

    void DockArea::forget(DockPanel& panel)
    {
        if(m_draggedPanel == &panel)
            stopDrag();

        std::erase(m_panels, &panel);
        m_layout->remove(panel);
        removeAction(*panel.m_toggleAction);
        showChanges();
    }

    void DockArea::showChanges()
    {
        for(DockPanel* panel : m_panels)
        {
            const DockNode* group = m_layout->findGroup(*panel);
            const bool isShown = group && DockLayout::isShown(*group);
            panel->setVisible(isShown && group->current == panel);
            panel->m_toggleAction->setChecked(panel->isOpen());
            panel->m_toggleAction->setEnabled(isShown || !panel->m_collapsed);
        }

        m_draggedSplit = nullptr;
        m_closingPanel = nullptr;
        m_place.reset();
        requestLayout();
    }

    void DockArea::reportChange()
    {
        if(onChanged)
            onChanged();
    }

    std::vector<DockArea::Tab> DockArea::getTabs(const DockNode& group) const
    {
        const Font* font = getFont();
        std::vector<Tab> tabs;

        if(!font)
            return tabs;

        std::vector<float> widths;

        for(const DockTab& tab : group.tabs)
        {
            if(!tab.open)
                continue;

            const float right = tab.panel->isClosable() ? k_closeSize + k_closeMargin * 2.0f : k_tabPadding;
            widths.push_back(k_tabPadding + std::ceil(font->measure(tab.panel->getTitle()).x) + right);
            tabs.push_back({tab.panel, group.position, widths.back()});
        }

        const float space = group.extent.x - k_tabGap * static_cast<float>(std::max<size_t>(tabs.size(), 1) - 1);
        const float maxWidth = findMaxTabWidth(widths, space);
        float left = group.position.x;

        for(Tab& tab : tabs)
        {
            tab.position.x = left;
            tab.width = std::min(tab.width, maxWidth);
            left += tab.width + k_tabGap;
        }

        return tabs;
    }

    std::optional<DockArea::Tab> DockArea::findTab(math::Vec2 point) const
    {
        for(const DockNode* group : m_layout->getShownGroups())
        {
            for(const Tab& tab : getTabs(*group))
            {
                const math::Vec2 local = point - tab.position;

                if(local.x >= 0.0f && local.y >= 0.0f && local.x < tab.width && local.y < k_tabHeight)
                    return tab;
            }
        }

        return std::nullopt;
    }

    DockNode* DockArea::findGroupAt(math::Vec2 point) const
    {
        constexpr float k_margin = DockLayout::k_handleSize * 0.5f;

        for(DockNode* group : m_layout->getShownGroups())
        {
            const math::Vec2 local = point - group->position + k_margin;
            const math::Vec2 size = group->extent + k_margin * 2.0f;

            if(local.x >= 0.0f && local.y >= 0.0f && local.x < size.x && local.y < size.y)
                return group;
        }

        return nullptr;
    }

    std::optional<DockArea::Place> DockArea::findPlace(math::Vec2 point) const
    {
        DockNode* group = findGroupAt(point);

        if(!group || !m_draggedPanel)
            return std::nullopt;

        const auto makeSide = [this](DockNode* target, DockSide side, const DockNode& node)
        {
            const int axis = getAxis(side);
            Place place{target, side, nullptr, node.position, node.extent};
            place.size[axis] = getSideSize(*m_draggedPanel, axis, node.extent[axis]);

            if(side == DockSide::Right || side == DockSide::Bottom)
                place.position[axis] += node.extent[axis] - place.size[axis];

            return place;
        };

        if(m_layout->getShownGroups().size() > 1)
            if(const DockSide side = findSide(point, getSize(), math::Vec2(k_outerZone)); side != DockSide::Center)
                return makeSide(nullptr, side, *m_layout->getRoot());

        const math::Vec2 local = point - group->position;
        const std::vector<Tab> tabs = getTabs(*group);

        if(local.y < k_tabHeight)
        {
            const auto next = std::ranges::find_if(tabs, [&point](const Tab& tab) { return point.x < tab.position.x + tab.width * 0.5f; });
            const float left = next != tabs.end() ? next->position.x - k_tabGap : tabs.back().position.x + tabs.back().width;

            Place place{group, DockSide::Center, next != tabs.end() ? next->panel : nullptr};
            place.position = {left + (k_tabGap - k_insertLine) * 0.5f, group->position.y};
            place.size = {k_insertLine, k_tabHeight};
            return place;
        }

        const bool isOwn = m_layout->findGroup(*m_draggedPanel) == group;
        const math::Vec2 size(group->extent.x, std::max(group->extent.y - k_tabHeight, 1.0f));
        const DockSide side = findSide(local - math::Vec2(0.0f, k_tabHeight), size, size * k_sideZone);

        if(side != DockSide::Center && !(isOwn && tabs.size() == 1))
            return makeSide(group, side, *group);

        return Place{group, DockSide::Center, isOwn ? m_draggedPanel : nullptr, group->position, group->extent};
    }

    std::string DockArea::getTabText(const Tab& tab) const
    {
        const float right = tab.panel->isClosable() ? k_closeSize + k_closeMargin * 2.0f : k_tabPadding;
        return shorten(*getFont(), tab.panel->getTitle(), std::max(tab.width - k_tabPadding - right, 0.0f), Elide::End);
    }

    bool DockArea::hitsCloseButton(const Tab& tab, math::Vec2 point)
    {
        if(!tab.panel->isClosable() || tab.width < k_minCloseTabWidth)
            return false;

        const math::Vec2 center = tab.position + math::Vec2(tab.width - k_closeMargin - k_closeSize * 0.5f, k_tabHeight * 0.5f);
        const math::Vec2 distance = glm::abs(point - center);
        return std::max(distance.x, distance.y) <= k_closeSize * 0.5f;
    }

    void DockArea::drawTab(Canvas& canvas, const Tab& tab, const DockNode& group) const
    {
        const Theme& theme = getTheme();
        const Font& font = *getFont();
        const bool isCurrent = group.current == tab.panel;

        const math::Vec2 mouse = m_mouse ? *m_mouse - tab.position : math::Vec2(-1.0f);
        const bool isHovered = !m_draggedPanel && mouse.x >= 0.0f && mouse.y >= 0.0f && mouse.x < tab.width && mouse.y < k_tabHeight;

        if(isCurrent)
            canvas.drawRect(tab.position, {tab.width, k_tabHeight + theme.radius * 2.0f}, theme.popup, theme.radius);
        else if(isHovered)
            canvas.drawRect(tab.position, {tab.width, k_tabHeight - k_tabGap}, theme.frame, theme.radius);

        if(isCurrent && tab.panel->containsFocus())
        {
            const float inset = std::min(theme.radius, tab.width * 0.5f);
            canvas.drawRect(tab.position + math::Vec2(inset, 0.0f), {tab.width - inset * 2.0f, k_tabAccent}, theme.accent);
        }

        const math::Vec2 textPosition = tab.position + math::Vec2(k_tabPadding, (k_tabHeight - font.getLineHeight()) * 0.5f);
        canvas.drawText(font, textPosition, getTabText(tab), isCurrent || isHovered ? theme.text : theme.textDim);

        if(!tab.panel->isClosable() || tab.width < k_minCloseTabWidth || !(isCurrent || isHovered))
            return;

        const math::Vec2 closePosition = tab.position + math::Vec2(tab.width - k_closeMargin - k_closeSize, (k_tabHeight - k_closeSize) * 0.5f);
        const bool closeHovered = isHovered && hitsCloseButton(tab, *m_mouse);

        if(closeHovered)
            canvas.drawRect(closePosition, math::Vec2(k_closeSize), theme.frameHovered, theme.fieldRadius);

        drawCross(canvas, closePosition + k_closeSize * 0.5f, closeHovered ? theme.text : theme.textDim);
    }
} //namespace vlx::ui
