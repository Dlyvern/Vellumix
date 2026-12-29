#include "dock_layout.hpp"

#include "vellumix/ui/dock_panel.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <format>
#include <iterator>
#include <optional>
#include <system_error>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr math::Vec2 k_minGroupSize(80.0f, 70.0f);
        constexpr std::string_view k_formatName = "dock";
        constexpr std::string_view k_formatVersion = "1";
        constexpr int k_maxDepth = 64;

        template<typename Visitor>
        void visit(DockNode* node, const Visitor& visitor)
        {
            if(!node)
                return;

            visitor(*node);
            visit(node->first.get(), visitor);
            visit(node->second.get(), visitor);
        }

        math::Vec2 getMinSize(const DockNode& node)
        {
            if(!node.isSplit())
                return k_minGroupSize;

            if(!DockLayout::isShown(*node.first))
                return getMinSize(*node.second);

            if(!DockLayout::isShown(*node.second))
                return getMinSize(*node.first);

            const int axis = node.getAxis();
            const math::Vec2 first = getMinSize(*node.first);
            const math::Vec2 second = getMinSize(*node.second);

            math::Vec2 size = glm::max(first, second);
            size[axis] = first[axis] + DockLayout::k_handleSize + second[axis];
            return size;
        }

        float getWantedSize(const DockNode& node, int axis)
        {
            if(node.size > 0.0f)
                return node.size;

            const DockNode* group = &node;

            while(group->isSplit())
                group = group->first.get();

            return group->tabs.front().panel->getPreferredSize()[axis];
        }

        float fitSplit(const DockNode& split, float firstExtent, float space)
        {
            const int axis = split.getAxis();
            const float minFirst = getMinSize(*split.first)[axis];
            const float minSecond = getMinSize(*split.second)[axis];
            const float fitted = std::max(std::min(firstExtent, space - minSecond), minFirst);
            return std::round(std::min(fitted, space));
        }

        void arrangeNode(DockNode& node, math::Vec2 position, math::Vec2 extent)
        {
            node.position = position;
            node.extent = extent;

            if(!node.isSplit())
                return;

            if(!DockLayout::isShown(*node.first) || !DockLayout::isShown(*node.second))
            {
                arrangeNode(DockLayout::isShown(*node.first) ? *node.first : *node.second, position, extent);
                return;
            }

            const int axis = node.getAxis();
            const float space = std::max(extent[axis] - DockLayout::k_handleSize, 0.0f);
            const float first = getWantedSize(*node.first, axis);
            const float second = getWantedSize(*node.second, axis);
            const bool firstFills = DockLayout::hasMain(*node.first);
            const bool secondFills = DockLayout::hasMain(*node.second);

            float split = first;

            if(firstFills == secondFills)
                split = space * first / std::max(first + second, 1.0f);
            else if(firstFills)
                split = space - second;

            split = fitSplit(node, split, space);

            math::Vec2 childExtent = extent;
            childExtent[axis] = split;
            arrangeNode(*node.first, position, childExtent);

            math::Vec2 secondPosition = position;
            secondPosition[axis] += split + DockLayout::k_handleSize;
            childExtent[axis] = space - split;
            arrangeNode(*node.second, secondPosition, childExtent);
        }

        void pickCurrent(DockNode& group, size_t index)
        {
            const auto isOpen = [](const DockTab& tab) { return tab.open; };
            const auto start = group.tabs.begin() + static_cast<std::ptrdiff_t>(std::min(index, group.tabs.size()));

            auto found = std::find_if(start, group.tabs.end(), isOpen);

            if(found == group.tabs.end())
            {
                const auto before = std::find_if(std::make_reverse_iterator(start), group.tabs.rend(), isOpen);
                found = before == group.tabs.rend() ? group.tabs.end() : before.base() - 1;
            }

            group.current = found == group.tabs.end() ? nullptr : found->panel;
        }

        std::unique_ptr<DockNode> join(std::unique_ptr<DockNode> first, std::unique_ptr<DockNode> second, Direction direction)
        {
            auto split = std::make_unique<DockNode>();
            split->direction = direction;
            split->first = std::move(first);
            split->second = std::move(second);
            split->first->parent = split.get();
            split->second->parent = split.get();
            return split;
        }

        void write(const DockNode& node, std::string& text)
        {
            if(node.isSplit())
            {
                text += std::format("{} {}\n", node.direction == Direction::Row ? "row" : "column", node.size);
                write(*node.first, text);
                write(*node.second, text);
                return;
            }

            text += std::format("group {}\n", node.size);

            for(const DockTab& tab : node.tabs)
            {
                if(tab.panel->isTemporary())
                    continue;

                const char* state = tab.open ? "open" : "closed";
                text += std::format("{} {}\n", tab.panel == node.current ? "current" : state, tab.panel->getName());
            }
        }

        class Reader
        {
        public:
            Reader(std::string_view text, std::vector<DockPanel*> panels) : m_text(text), m_panels(std::move(panels))
            {

            }

            bool read(std::unique_ptr<DockNode>& root)
            {
                const Line header = takeLine(m_text);

                if(header.word != k_formatName || header.value != k_formatVersion)
                    return false;

                return isAtEnd() || (readNode(root, 0) && isAtEnd());
            }

        private:
            struct Line
            {
                std::string_view word;
                std::string_view value;
            };

            static Line takeLine(std::string_view& text)
            {
                const size_t end = text.find('\n');
                std::string_view line = text.substr(0, end);
                text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);

                if(line.ends_with('\r'))
                    line.remove_suffix(1);

                const size_t space = line.find(' ');
                return space == std::string_view::npos ? Line{line, {}} : Line{line.substr(0, space), line.substr(space + 1)};
            }

            static std::optional<float> readSize(std::string_view text)
            {
                float size = 0.0f;
                const char* end = text.data() + text.size();
                const std::from_chars_result result = std::from_chars(text.data(), end, size);

                if(result.ec != std::errc{} || result.ptr != end || !std::isfinite(size) || size < 0.0f)
                    return std::nullopt;

                return size;
            }

            bool isAtEnd() const
            {
                return m_text.find_first_not_of(" \r\n") == std::string_view::npos;
            }

            bool readNode(std::unique_ptr<DockNode>& result, int depth)
            {
                const Line line = takeLine(m_text);
                const std::optional<float> size = readSize(line.value);

                if(!size || depth > k_maxDepth)
                    return false;

                if(line.word == "group")
                    result = readGroup();
                else if(line.word != "row" && line.word != "column")
                    return false;
                else if(!readSplit(result, line.word == "row" ? Direction::Row : Direction::Column, depth))
                    return false;

                if(result)
                    result->size = *size;

                return true;
            }

            bool readSplit(std::unique_ptr<DockNode>& result, Direction direction, int depth)
            {
                std::unique_ptr<DockNode> first;
                std::unique_ptr<DockNode> second;

                if(!readNode(first, depth + 1) || !readNode(second, depth + 1))
                    return false;

                if(first && second)
                    result = join(std::move(first), std::move(second), direction);
                else
                    result = first ? std::move(first) : std::move(second);

                return true;
            }

            std::unique_ptr<DockNode> readGroup()
            {
                auto group = std::make_unique<DockNode>();

                while(true)
                {
                    std::string_view rest = m_text;
                    const Line line = takeLine(rest);

                    if(line.word != "current" && line.word != "open" && line.word != "closed")
                        break;

                    m_text = rest;
                    const auto found = std::ranges::find(m_panels, line.value, &DockPanel::getName);

                    if(found == m_panels.end())
                        continue;

                    group->tabs.push_back({*found, line.word != "closed"});

                    if(line.word == "current")
                        group->current = *found;

                    m_panels.erase(found);
                }

                if(!group->current)
                    pickCurrent(*group, 0);

                return group->tabs.empty() ? nullptr : std::move(group);
            }

            std::string_view m_text;
            std::vector<DockPanel*> m_panels;
        };
    } //namespace

    void DockLayout::addTab(DockNode& group, DockTab tab, const DockPanel* before)
    {
        const auto position = std::ranges::find(group.tabs, before, &DockTab::panel);
        group.tabs.insert(position, tab);

        if(!group.current && tab.open)
            group.current = tab.panel;
    }

    void DockLayout::addSide(DockNode* target, DockTab tab, DockSide side, float size, float targetSize)
    {
        auto added = std::make_unique<DockNode>();
        added->size = size;
        addTab(*added, tab);

        if(!m_root)
        {
            m_root = std::move(added);
            return;
        }

        if(!target)
            target = m_root.get();

        const bool isFirst = side == DockSide::Left || side == DockSide::Top;
        const Direction direction = side == DockSide::Left || side == DockSide::Right ? Direction::Row : Direction::Column;

        std::unique_ptr<DockNode>& slot = getSlot(*target);
        std::unique_ptr<DockNode> old = std::move(slot);
        DockNode* parent = old->parent;
        const float oldSize = std::exchange(old->size, targetSize);

        slot = isFirst ? join(std::move(added), std::move(old), direction) : join(std::move(old), std::move(added), direction);
        slot->parent = parent;
        slot->size = oldSize;
    }

    void DockLayout::remove(const DockPanel& panel)
    {
        DockNode* group = findGroup(panel);

        if(!group)
            return;

        const auto tab = std::ranges::find(group->tabs, &panel, &DockTab::panel);
        const auto index = static_cast<size_t>(tab - group->tabs.begin());
        group->tabs.erase(tab);

        if(!group->tabs.empty())
        {
            if(group->current == &panel)
                pickCurrent(*group, index);

            return;
        }

        const DockNode* split = group->parent;

        if(!split)
        {
            m_root.reset();
            return;
        }

        std::unique_ptr<DockNode>& slot = getSlot(*split);
        std::unique_ptr<DockNode> removed = std::move(slot);
        slot = std::move(removed->first.get() == group ? removed->second : removed->first);
        slot->parent = removed->parent;
        slot->size = removed->size;
    }

    void DockLayout::setOpen(const DockPanel& panel, bool open)
    {
        DockNode* group = findGroup(panel);

        if(!group)
            return;

        const auto tab = std::ranges::find(group->tabs, &panel, &DockTab::panel);
        tab->open = open;

        if(open && !group->current)
            group->current = tab->panel;
        else if(!open && group->current == &panel)
            pickCurrent(*group, static_cast<size_t>(tab - group->tabs.begin()));
    }

    void DockLayout::setCurrent(DockPanel& panel)
    {
        if(DockNode* group = findGroup(panel); group && isOpen(panel))
            group->current = &panel;
    }

    void DockLayout::arrange(math::Vec2 size)
    {
        if(m_root)
            arrangeNode(*m_root, {}, size);
    }

    void DockLayout::resize(DockNode& split, float firstExtent)
    {
        const float space = std::max(split.extent[split.getAxis()] - k_handleSize, 0.0f);
        const float first = fitSplit(split, firstExtent, space);

        split.first->size = first;
        split.second->size = space - first;
    }

    DockNode* DockLayout::getRoot() const
    {
        return m_root.get();
    }

    DockNode* DockLayout::getMainGroup() const
    {
        DockNode* found = nullptr;
        bool foundMain = false;

        visit(m_root.get(), [&](DockNode& node)
        {
            const bool isMain = std::ranges::any_of(node.tabs, [](const DockTab& tab) { return tab.panel->isMain(); });

            if(node.isSplit() || (found && (foundMain || !isMain)))
                return;

            found = &node;
            foundMain = isMain;
        });

        return found;
    }

    std::vector<DockNode*> DockLayout::getShownGroups() const
    {
        std::vector<DockNode*> groups;

        visit(m_root.get(), [&groups](DockNode& node)
        {
            if(!node.isSplit() && isShown(node))
                groups.push_back(&node);
        });

        return groups;
    }

    DockNode* DockLayout::findGroup(const DockPanel& panel) const
    {
        DockNode* found = nullptr;

        visit(m_root.get(), [&](DockNode& node)
        {
            if(std::ranges::find(node.tabs, &panel, &DockTab::panel) != node.tabs.end())
                found = &node;
        });

        return found;
    }

    DockNode* DockLayout::findSplitAt(math::Vec2 point) const
    {
        DockNode* found = nullptr;

        visit(m_root.get(), [&](DockNode& node)
        {
            if(!node.isSplit() || !isShown(*node.first) || !isShown(*node.second))
                return;

            const math::Vec2 local = point - getHandlePosition(node);
            const math::Vec2 extent = getHandleExtent(node);

            if(local.x >= 0.0f && local.y >= 0.0f && local.x < extent.x && local.y < extent.y)
                found = &node;
        });

        return found;
    }

    bool DockLayout::isOpen(const DockPanel& panel) const
    {
        const DockNode* group = findGroup(panel);
        return group && std::ranges::find(group->tabs, &panel, &DockTab::panel)->open;
    }

    math::Vec2 DockLayout::getHandlePosition(const DockNode& split)
    {
        math::Vec2 position = split.position;
        position[split.getAxis()] += split.first->extent[split.getAxis()];
        return position;
    }

    math::Vec2 DockLayout::getHandleExtent(const DockNode& split)
    {
        math::Vec2 extent = split.extent;
        extent[split.getAxis()] = k_handleSize;
        return extent;
    }

    bool DockLayout::hasMain(const DockNode& node)
    {
        if(node.isSplit())
            return hasMain(*node.first) || hasMain(*node.second);

        return std::ranges::any_of(node.tabs, [](const DockTab& tab) { return tab.open && tab.panel->isMain(); });
    }

    bool DockLayout::isShown(const DockNode& node)
    {
        if(node.isSplit())
            return isShown(*node.first) || isShown(*node.second);

        return std::ranges::any_of(node.tabs, [](const DockTab& tab) { return tab.open && !tab.panel->isCollapsed(); });
    }

    std::string DockLayout::save() const
    {
        std::string text = std::format("{} {}\n", k_formatName, k_formatVersion);

        if(m_root)
            write(*m_root, text);

        return text;
    }

    bool DockLayout::load(std::string_view text, const std::vector<DockPanel*>& panels)
    {
        std::unique_ptr<DockNode> root;

        if(!Reader(text, panels).read(root))
            return false;

        m_root = std::move(root);
        return true;
    }

    std::unique_ptr<DockNode>& DockLayout::getSlot(const DockNode& node)
    {
        if(!node.parent)
            return m_root;

        return node.parent->first.get() == &node ? node.parent->first : node.parent->second;
    }
} //namespace vlx::ui
