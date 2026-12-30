#include "vellumix/ui/tree_view.hpp"

#include "icons.hpp"
#include "rename_field.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/key_event.hpp"
#include "vellumix/ui/scroll_area.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <unordered_set>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_indent = 16.0f;
        constexpr float k_left = 4.0f;
        constexpr float k_iconSize = 14.0f;
        constexpr float k_iconSpace = 5.0f;
        constexpr float k_iconGap = 6.0f;
        constexpr float k_countGap = 8.0f;
        constexpr float k_minRenameWidth = 80.0f;
    } //namespace

    TreeItem::TreeItem(TreeView& view, TreeItem* parent, std::string text) : m_view(view), m_parent(parent), m_text(std::move(text))
    {

    }

    TreeItem& TreeItem::addItem(std::string text)
    {
        m_children.push_back(std::make_unique<TreeItem>(m_view, this, std::move(text)));
        m_view.invalidate();
        return *m_children.back();
    }

    void TreeItem::remove()
    {
        m_view.forget(*this);
        m_view.invalidate();
        detach();
    }

    void TreeItem::setParent(TreeItem* parent)
    {
        TreeItem* target = parent ? parent : m_view.m_root.get();

        if(target == m_parent || target == this || target->isInside(*this))
            return;

        std::unique_ptr<TreeItem> self = detach();
        m_parent = target;
        target->m_children.push_back(std::move(self));
        m_view.invalidate();
    }

    void TreeItem::setIndex(size_t index)
    {
        auto& siblings = m_parent->m_children;
        const auto self = std::ranges::find(siblings, this, &std::unique_ptr<TreeItem>::get);
        const auto target = siblings.begin() + static_cast<std::ptrdiff_t>(std::min(index, siblings.size() - 1));

        if(target == self)
            return;

        if(target < self)
            std::rotate(target, self, self + 1);
        else
            std::rotate(self, self + 1, target + 1);

        m_view.invalidate();
    }

    void TreeItem::setText(std::string text)
    {
        if(text == m_text)
            return;

        m_text = std::move(text);

        if(m_view.isFiltered())
            m_view.invalidate();
        else
            m_view.requestRedraw();
    }

    void TreeItem::setIcon(IconFunction icon)
    {
        if(icon == m_icon)
            return;

        m_icon = icon;
        m_view.requestRedraw();
    }

    void TreeItem::setBitmap(std::shared_ptr<const Bitmap> bitmap)
    {
        if(bitmap == m_bitmap)
            return;

        m_bitmap = std::move(bitmap);
        m_view.requestRedraw();
    }

    void TreeItem::setDim(bool dim)
    {
        if(dim == m_dim)
            return;

        m_dim = dim;
        m_view.requestRedraw();
    }

    void TreeItem::setOpen(bool open)
    {
        if(open == m_open)
            return;

        m_open = open;

        if(!m_children.empty())
            m_view.invalidate();
    }

    void TreeItem::setId(uint64_t id)
    {
        m_id = id;
    }

    TreeItem* TreeItem::getParent() const
    {
        return m_parent && m_parent->m_parent ? m_parent : nullptr;
    }

    size_t TreeItem::getChildCount() const
    {
        return m_children.size();
    }

    TreeItem& TreeItem::getChild(size_t index) const
    {
        return *m_children[index];
    }

    const std::string& TreeItem::getText() const
    {
        return m_text;
    }

    IconFunction TreeItem::getIcon() const
    {
        return m_icon;
    }

    const Bitmap* TreeItem::getBitmap() const
    {
        return m_bitmap.get();
    }

    uint64_t TreeItem::getId() const
    {
        return m_id;
    }

    bool TreeItem::isDim() const
    {
        return m_dim;
    }

    bool TreeItem::isOpen() const
    {
        return m_open;
    }

    bool TreeItem::isInside(const TreeItem& item) const
    {
        for(const TreeItem* parent = m_parent; parent; parent = parent->m_parent)
            if(parent == &item)
                return true;

        return false;
    }

    std::unique_ptr<TreeItem> TreeItem::detach()
    {
        auto& siblings = m_parent->m_children;
        const auto self = std::ranges::find(siblings, this, &std::unique_ptr<TreeItem>::get);

        std::unique_ptr<TreeItem> result = std::move(*self);
        siblings.erase(self);
        return result;
    }

    class TreeView::List : public Widget
    {
    public:
        explicit List(TreeView& tree) : m_tree(tree)
        {

        }

        void forget(const TreeItem& item)
        {
            if(m_grabbed == &item || isDragged(item))
                release();
        }

        void release()
        {
            m_grabbed = nullptr;
            m_dragged.clear();
            stopDrag();
        }

        void clearHover()
        {
            m_hovered = false;
            requestRedraw();
        }

    protected:
        math::Vec2 measure() const override
        {
            m_tree.updateRows();
            const size_t rows = m_tree.m_rows.size() + (m_tree.m_hasDropRow ? 1 : 0);
            return {0.0f, static_cast<float>(rows) * m_tree.m_rowHeight};
        }

        void onLayout() override
        {
            if(!m_tree.m_renamed)
                return;

            const size_t index = m_tree.findRow(m_tree.m_renamed);

            if(index >= m_tree.m_rows.size())
                return;

            const float left = getTextLeft(m_tree.m_rows[index]) - RenameField::k_padding;
            const float width = std::max(getSize().x - left, k_minRenameWidth);
            place(*m_tree.m_renameField, {getSize().x - width, static_cast<float>(index) * m_tree.m_rowHeight}, {width, m_tree.m_rowHeight});
        }

        void onDraw(Canvas& canvas) override
        {
            const Font* font = getFont();

            if(!font)
                return;

            const auto [first, end] = m_tree.findVisible();
            const std::optional<size_t> hovered = m_hovered ? findRowAt(m_mouse) : std::nullopt;

            for(size_t i = first; i < end; ++i)
                drawRow(canvas, *font, i, i == hovered);

            if(m_dropPosition)
                drawDropTarget(canvas, findRowAt(*m_dropPosition));
        }

        void onMouseEnter() override
        {
            m_hovered = true;
            requestRedraw();
        }

        void onMouseLeave() override
        {
            m_hovered = false;
            requestRedraw();
        }

        void onMouseMove(math::Vec2 position) override
        {
            m_mouse = position;
            m_hovered = true;
            requestRedraw();
        }

        void onMousePress(math::Vec2 position) override
        {
            const std::optional<size_t> index = findRowAt(position);
            m_modifiers = m_tree.m_multiSelect ? getModifiers() : Modifiers{};

            if(!index)
            {
                if(!m_modifiers.control && !m_modifiers.shift)
                    m_tree.pick(nullptr, {});

                return;
            }

            TreeItem* item = m_tree.m_rows[*index].item;

            if(isOverArrow(*index, position.x))
            {
                item->setOpen(!item->isOpen());
                return;
            }

            m_grabbed = item;
            m_picksOnRelease = m_tree.onDragStarted || m_tree.m_selection.contains(item);

            if(!m_picksOnRelease)
                m_tree.pick(item, m_modifiers);
        }

        void onMouseRelease(bool inside) override
        {
            if(m_dragging)
                return;

            TreeItem* item = std::exchange(m_grabbed, nullptr);

            if(item && inside && m_picksOnRelease)
                m_tree.pick(item, m_modifiers);
        }

        std::optional<DragData> onDragStart(math::Vec2 position) override
        {
            if(!m_grabbed)
                return std::nullopt;

            const std::vector<TreeItem*> items = m_tree.isSelected(*m_grabbed) ? m_tree.getTopSelection() : std::vector{m_grabbed};
            m_dragged = items;

            DragData data;
            data.text = items.size() > 1 ? std::to_string(items.size()) + " items" : items.front()->getText();
            data.icon = m_grabbed->getIcon();

            if(m_tree.onDragStarted)
                m_tree.onDragStarted(items, data);

            if(!m_grabbed || (!m_tree.m_movable && !data.value.has_value()))
            {
                m_dragged.clear();
                return std::nullopt;
            }

            m_dragging = true;
            return data;
        }

        void onDragEnd(bool dropped) override
        {
            m_grabbed = nullptr;
            m_dragged.clear();
            m_dragging = false;
        }

        bool onDragOver(const DragData& data, math::Vec2 position) override
        {
            TreeItem* target = findItemAt(position);
            const bool accepts = m_dragging ? canMove(target) : m_tree.canDrop && m_tree.canDrop(data, target);

            m_dropPosition = accepts ? std::optional(position) : std::nullopt;
            return accepts;
        }

        void onDragLeave() override
        {
            m_dropPosition.reset();
            requestRedraw();
        }

        void onDrop(const DragData& data, math::Vec2 position) override
        {
            TreeItem* target = findItemAt(position);

            if(!m_dragging)
            {
                if(m_tree.onDropped)
                    m_tree.onDropped(data, target);

                return;
            }

            if(!canMove(target))
                return;

            std::vector<TreeItem*> moved;

            for(TreeItem* item : m_dragged)
            {
                if(item->getParent() == target)
                    continue;

                item->setParent(target);
                moved.push_back(item);
            }

            if(target)
                target->setOpen(true);

            if(m_tree.onMoved)
                m_tree.onMoved(moved);
        }

        void onDoubleClick(math::Vec2 position) override
        {
            const std::optional<size_t> index = findRowAt(position);

            if(!index || isOverArrow(*index, position.x) || m_modifiers.control || m_modifiers.shift)
                return;

            if(m_tree.onActivated)
                m_tree.onActivated(*m_tree.m_rows[*index].item);
        }

        bool onRightClick(math::Vec2 position) override
        {
            m_tree.finishRename(true);

            TreeItem* item = findItemAt(position);

            if(item && !m_tree.m_selection.contains(item))
                m_tree.pick(item, {});
            else if(item && m_tree.m_selection.setCurrent(*item))
                m_tree.reportSelection();

            if(!m_tree.onMenuRequested)
                return false;

            m_tree.onMenuRequested(item ? m_tree.m_selection.getCurrent() : nullptr, position + getRootPosition() - m_tree.getRootPosition());
            return true;
        }

    private:
        static float getArrowLeft(const Row& row)
        {
            return k_left + static_cast<float>(row.depth) * k_indent;
        }

        float getIconBox() const
        {
            return std::max(m_tree.m_rowHeight - k_iconSpace * 2.0f, k_iconSize);
        }

        float getTextLeft(const Row& row) const
        {
            const bool hasIcon = row.item->getIcon() || row.item->getBitmap();
            return getArrowLeft(row) + k_indent + k_iconGap + (hasIcon ? getIconBox() + k_iconGap : 0.0f);
        }

        bool isDragged(const TreeItem& item) const
        {
            return std::ranges::find(m_dragged, &item) != m_dragged.end();
        }

        bool canMove(const TreeItem* target) const
        {
            if(!m_tree.m_movable)
                return false;

            for(const TreeItem* parent = target; parent; parent = parent->getParent())
                if(isDragged(*parent))
                    return false;

            return std::ranges::any_of(m_dragged, [target](const TreeItem* item) { return item->getParent() != target; });
        }

        TreeItem* findItemAt(math::Vec2 position) const
        {
            const std::optional<size_t> index = findRowAt(position);
            return index ? m_tree.m_rows[*index].item : nullptr;
        }

        std::optional<size_t> findRowAt(math::Vec2 position) const
        {
            m_tree.updateRows();

            if(position.x < 0.0f || position.x >= getSize().x || position.y < 0.0f)
                return std::nullopt;

            const auto index = static_cast<size_t>(position.y / m_tree.m_rowHeight);
            return index < m_tree.m_rows.size() ? std::optional(index) : std::nullopt;
        }

        bool isOverArrow(size_t index, float x) const
        {
            const Row& row = m_tree.m_rows[index];
            const float left = getArrowLeft(row);
            return row.item->getChildCount() > 0 && !m_tree.isFiltered() && x >= left && x < left + k_indent;
        }

        void drawRow(Canvas& canvas, const Font& font, size_t index, bool hovered)
        {
            const Theme& theme = getTheme();
            const Row& row = m_tree.m_rows[index];
            const TreeItem& item = *row.item;
            const bool selected = m_tree.isSelected(item);
            const bool active = m_tree.m_focused || m_tree.m_renamed;

            const float height = m_tree.m_rowHeight;
            const float top = static_cast<float>(index) * height;
            const float center = top + height * 0.5f;
            const float width = getSize().x;
            const float textTop = center - font.getLineHeight() * 0.5f;

            if(selected)
                canvas.drawRect({0.0f, top}, {width, height}, active ? theme.framePressed : theme.frameHovered, theme.fieldRadius);
            else if(hovered)
                canvas.drawRect({0.0f, top}, {width, height}, theme.frame, theme.fieldRadius);

            for(int level = 0; level < row.depth; ++level)
                canvas.drawRect({k_left + (static_cast<float>(level) + 0.5f) * k_indent - 0.5f, top}, {1.0f, height}, theme.border);

            const float arrowLeft = getArrowLeft(row);

            if(item.getChildCount() > 0)
            {
                const math::Vec2 arrow(arrowLeft + k_indent * 0.5f, center);
                const Color color = hovered && isOverArrow(index, m_mouse.x) ? theme.text : theme.textDim;

                if(row.isOpen)
                    drawArrowDown(canvas, arrow, color);
                else
                    drawArrowRight(canvas, arrow, color);
            }

            float x = getTextLeft(row);

            const float box = getIconBox();
            const math::Vec2 iconCenter(x - k_iconGap - box * 0.5f, center);

            if(item.getBitmap())
                canvas.drawBitmapFitted(*item.getBitmap(), iconCenter - box * 0.5f, math::Vec2(box), theme.fieldRadius);
            else if(item.getIcon())
                item.getIcon()(canvas, iconCenter, k_iconSize, selected ? theme.text : theme.textDim);

            const bool dim = item.isDim() || !row.isMatch || !isEnabled();
            canvas.drawText(font, {x, textTop}, item.getText(), dim ? theme.textDim : theme.text);

            if(m_tree.m_countsVisible && item.getChildCount() > 0 && !m_tree.isFiltered())
            {
                x += font.measure(item.getText()).x + k_countGap;
                canvas.drawText(font, {x, textTop}, std::to_string(item.getChildCount()), theme.textDim);
            }
        }

        void drawDropTarget(Canvas& canvas, std::optional<size_t> index)
        {
            const Theme& theme = getTheme();
            math::Vec2 position(0.0f, std::round(m_tree.m_area->getScroll()));
            math::Vec2 size(getSize().x, m_tree.m_area->getSize().y);

            if(index)
            {
                position.y = static_cast<float>(*index) * m_tree.m_rowHeight;
                size.y = m_tree.m_rowHeight;
            }

            canvas.drawBorder(position, size, theme.accent, 1.0f, theme.fieldRadius);
        }

        TreeView& m_tree;
        TreeItem* m_grabbed{nullptr};
        std::vector<TreeItem*> m_dragged;
        Modifiers m_modifiers;
        math::Vec2 m_mouse{0.0f};
        std::optional<math::Vec2> m_dropPosition;
        bool m_picksOnRelease{false};
        bool m_hovered{false};
        bool m_dragging{false};
    };

    TreeView::TreeView() : m_root(std::make_unique<TreeItem>(*this, nullptr, std::string()))
    {
        m_area = &add<ScrollArea>();
        m_area->getContent().setLayout({Direction::Column});
        m_list = &m_area->getContent().add<List>(*this);
        m_list->setStretch(1.0f);

        m_renameField = &m_list->add<RenameField>();
        m_renameField->onFinished = [this](bool accept) { finishRename(accept); };
    }

    TreeItem& TreeView::addItem(std::string text)
    {
        return m_root->addItem(std::move(text));
    }

    void TreeView::removeItems(const std::vector<TreeItem*>& items)
    {
        const std::unordered_set<const TreeItem*> removed(items.begin(), items.end());
        std::unordered_set<TreeItem*> parents;

        for(const TreeItem* item : items)
        {
            const TreeItem* parent = item->m_parent;

            while(parent && !removed.contains(parent))
                parent = parent->m_parent;

            if(parent)
                continue;

            forget(*item);
            parents.insert(item->m_parent);
        }

        for(TreeItem* parent : parents)
            std::erase_if(parent->m_children, [&removed](const auto& child) { return removed.contains(child.get()); });

        if(!parents.empty())
            invalidate();
    }

    void TreeView::sortItems(TreeItem* parent, const std::function<bool(const TreeItem&, const TreeItem&)>& isBefore)
    {
        std::ranges::stable_sort(parent ? parent->m_children : m_root->m_children, [&isBefore](const auto& first, const auto& second) { return isBefore(*first, *second); });
        invalidate();
    }

    void TreeView::clear()
    {
        m_list->release();
        finishRename(false);
        m_selection.clear();
        m_reveal = nullptr;
        m_root->m_children.clear();
        invalidate();
    }

    void TreeView::setSelected(TreeItem* item)
    {
        if(!m_selection.selectOnly(item))
            return;

        if(item)
            openParents(*item);

        m_reveal = item;
        requestLayout();
    }

    void TreeView::setSelection(const std::vector<TreeItem*>& items)
    {
        setSelected(items.empty() ? nullptr : items.back());

        if(m_multiSelect && m_selection.selectAll(items))
            requestRedraw();
    }

    void TreeView::selectAll()
    {
        updateRows();

        if(m_multiSelect && m_selection.selectAll(getMatches()))
            requestRedraw();
    }

    void TreeView::startRename(TreeItem& item)
    {
        if(&item == m_renamed || (canRename && !canRename(item)))
            return;

        TreeItem* previous = std::exchange(m_renamed, &item);
        const std::optional<std::string> text = previous ? m_renameField->finish() : std::nullopt;

        openParents(item);
        m_reveal = &item;
        requestLayout();
        m_renameField->start(item.getText());

        if(text)
            applyRename(*previous, *text);
    }

    void TreeView::setFilter(std::function<bool(const TreeItem&)> filter)
    {
        m_filter = std::move(filter);
        m_reveal = getSelected();
        invalidate();
    }

    void TreeView::setMultiSelect(bool multiSelect)
    {
        if(multiSelect == m_multiSelect)
            return;

        m_multiSelect = multiSelect;

        if(!multiSelect && m_selection.selectOnly(getSelected()))
            requestRedraw();
    }

    void TreeView::setMovable(bool movable)
    {
        if(movable == m_movable)
            return;

        m_movable = movable;
        m_list->release();
        requestLayout();
    }

    void TreeView::setCountsVisible(bool visible)
    {
        if(visible == m_countsVisible)
            return;

        m_countsVisible = visible;
        requestRedraw();
    }

    void TreeView::setRowHeight(float height)
    {
        height = std::max(height, k_defaultRowHeight);

        if(height == m_rowHeight)
            return;

        m_rowHeight = height;
        m_reveal = getSelected();
        m_list->requestLayout();
    }

    TreeItem* TreeView::getSelected() const
    {
        if(m_selection.contains(m_selection.getCurrent()))
            return m_selection.getCurrent();

        const std::vector<TreeItem*> items = getSelection();
        return items.empty() ? nullptr : items.front();
    }

    std::vector<TreeItem*> TreeView::getSelection() const
    {
        std::vector<TreeItem*> result;
        collectSelection(*m_root, false, result);
        return result;
    }

    std::vector<TreeItem*> TreeView::getTopSelection() const
    {
        std::vector<TreeItem*> result;
        collectSelection(*m_root, true, result);
        return result;
    }

    bool TreeView::isSelected(const TreeItem& item) const
    {
        return m_selection.contains(&item);
    }

    size_t TreeView::getItemCount() const
    {
        return m_root->getChildCount();
    }

    TreeItem& TreeView::getItem(size_t index) const
    {
        return m_root->getChild(index);
    }

    size_t TreeView::getMatchCount()
    {
        updateRows();
        return m_matchCount;
    }

    std::vector<TreeItem*> TreeView::getVisibleItems()
    {
        updateRows();

        const auto [first, end] = findVisible();
        std::vector<TreeItem*> items;
        items.reserve(end - first);

        for(size_t i = first; i < end; ++i)
            items.push_back(m_rows[i].item);

        return items;
    }

    float TreeView::getRowHeight() const
    {
        return m_rowHeight;
    }

    bool TreeView::isFiltered() const
    {
        return m_filter != nullptr;
    }

    bool TreeView::isMultiSelect() const
    {
        return m_multiSelect;
    }

    bool TreeView::isMovable() const
    {
        return m_movable;
    }

    math::Vec2 TreeView::measure() const
    {
        return {200.0f, 200.0f};
    }

    void TreeView::onLayout()
    {
        place(*m_area, {}, getSize());
        updateRows();

        const bool hasDropRow = m_movable || canDrop;

        if(hasDropRow != m_hasDropRow)
        {
            m_hasDropRow = hasDropRow;
            m_list->requestLayout();
        }

        if(m_renamed && findRow(m_renamed) >= m_rows.size())
            finishRename(false);

        if(m_reveal && getSize().y > 0.0f)
            revealItem();
    }

    bool TreeView::acceptsFocus() const
    {
        return true;
    }

    void TreeView::onFocusGained()
    {
        m_focused = true;
        requestRedraw();
    }

    void TreeView::onFocusLost()
    {
        m_focused = false;
        requestRedraw();
    }

    bool TreeView::onKeyPress(const KeyEvent& event)
    {
        using platform::Key;

        updateRows();

        if(m_rows.empty())
            return false;

        if(event.control)
        {
            if(!m_multiSelect || event.key != Key::A)
                return false;

            if(m_selection.selectAll(getMatches()))
                reportSelection();

            return true;
        }

        const TreeItem* start = m_selection.getCurrent() ? m_selection.getCurrent() : getSelected();
        const size_t last = m_rows.size() - 1;
        size_t current = findRow(start);

        for(const TreeItem* parent = start; parent && current > last; parent = parent->getParent())
            current = findRow(parent);

        const bool found = current <= last;
        TreeItem* item = found ? m_rows[current].item : nullptr;
        const size_t page = std::max<size_t>(static_cast<size_t>(getSize().y / m_rowHeight), 2) - 1;

        switch(event.key)
        {
            case Key::Up:
                pickRow(found && current > 0 ? current - 1 : 0, event.shift);
                return true;

            case Key::Down:
                pickRow(found ? std::min(current + 1, last) : 0, event.shift);
                return true;

            case Key::PageUp:
                pickRow(found && current > page ? current - page : 0, event.shift);
                return true;

            case Key::PageDown:
                pickRow(found ? std::min(current + page, last) : 0, event.shift);
                return true;

            case Key::Home:
                pickRow(0, event.shift);
                return true;

            case Key::End:
                pickRow(last, event.shift);
                return true;

            case Key::Left:
                if(found && m_rows[current].isOpen && item->getChildCount() > 0 && !isFiltered())
                    item->setOpen(false);
                else if(found && item->getParent())
                    pickRow(findRow(item->getParent()), false);

                return true;

            case Key::Right:
                if(found && m_rows[current].isOpen && current < last && m_rows[current + 1].depth > m_rows[current].depth)
                    pickRow(current + 1, false);
                else if(found && item->getChildCount() > 0 && !isFiltered())
                    item->setOpen(true);

                return true;

            case Key::Enter:
            case Key::NumpadEnter:
                if(!found || !isSelected(*item) || !onActivated)
                    return false;

                if(!event.repeated)
                    onActivated(*item);

                return true;

            case Key::F2:
                if(!found || !isSelected(*item) || !onRenamed)
                    return false;

                startRename(*item);
                return true;

            default:
                return false;
        }
    }

    void TreeView::invalidate()
    {
        m_rows.clear();
        m_rowsChanged = true;
        m_list->requestLayout();
    }

    void TreeView::forget(const TreeItem& item)
    {
        m_selection.forget(item);
        m_list->forget(item);

        if(m_reveal == &item)
            m_reveal = nullptr;

        if(m_renamed == &item)
            finishRename(false);

        for(const auto& child : item.m_children)
            forget(*child);
    }

    void TreeView::updateRows()
    {
        if(!m_rowsChanged)
            return;

        m_rowsChanged = false;
        m_matchCount = 0;
        m_rows.clear();

        for(const auto& item : m_root->m_children)
            addRow(*item, 0);
    }

    bool TreeView::addRow(TreeItem& item, int depth)
    {
        const bool filtered = isFiltered();
        const bool isMatch = !filtered || m_filter(item);
        const bool isOpen = filtered || item.m_open;
        const size_t index = m_rows.size();
        bool found = isMatch;

        m_rows.push_back({&item, depth, isOpen, isMatch});

        if(isMatch)
            ++m_matchCount;

        if(isOpen)
            for(const auto& child : item.m_children)
                found |= addRow(*child, depth + 1);

        if(filtered)
            m_rows[index].isOpen = m_rows.size() > index + 1;

        if(!found)
            m_rows.resize(index);

        return found;
    }

    size_t TreeView::findRow(const TreeItem* item) const
    {
        const auto row = std::ranges::find(m_rows, item, &Row::item);
        return static_cast<size_t>(row - m_rows.begin());
    }

    std::pair<size_t, size_t> TreeView::findVisible() const
    {
        const auto first = static_cast<size_t>(m_area->getScroll() / m_rowHeight);
        const auto count = static_cast<size_t>(m_area->getSize().y / m_rowHeight) + 2;
        const size_t end = std::min(first + count, m_rows.size());
        return {std::min(first, end), end};
    }

    std::vector<TreeItem*> TreeView::getMatches(const TreeItem* extra) const
    {
        std::vector<TreeItem*> result;
        result.reserve(m_rows.size());

        for(const Row& row : m_rows)
            if(row.isMatch || row.item == extra)
                result.push_back(row.item);

        return result;
    }

    void TreeView::collectSelection(const TreeItem& parent, bool topOnly, std::vector<TreeItem*>& result) const
    {
        for(const auto& child : parent.m_children)
        {
            if(result.size() == m_selection.getCount())
                return;

            const bool selected = isSelected(*child);

            if(selected)
                result.push_back(child.get());

            if(!selected || !topOnly)
                collectSelection(*child, topOnly, result);
        }
    }

    void TreeView::openParents(const TreeItem& item)
    {
        for(TreeItem* parent = item.getParent(); parent; parent = parent->getParent())
            parent->setOpen(true);
    }

    void TreeView::pick(TreeItem* item, Modifiers modifiers)
    {
        bool changed = false;

        if(item && modifiers.shift)
            changed = m_selection.selectRange(*item, getMatches(item), modifiers.control);
        else if(item && modifiers.control)
            changed = m_selection.toggle(*item);
        else
            changed = m_selection.selectOnly(item);

        if(changed)
            reportSelection();
    }

    void TreeView::pickRow(size_t index, bool extend)
    {
        TreeItem* item = m_rows[index].item;

        m_list->clearHover();
        m_reveal = item;
        requestLayout();
        pick(item, {.shift = extend && m_multiSelect});
    }

    void TreeView::reportSelection()
    {
        requestRedraw();

        if(onSelected)
            onSelected(getSelected());
    }

    void TreeView::finishRename(bool accept)
    {
        TreeItem* item = std::exchange(m_renamed, nullptr);

        if(!item)
            return;

        const std::optional<std::string> text = m_renameField->finish();

        if(m_renameField->isFocused())
            requestFocus();

        if(accept && text)
            applyRename(*item, *text);
    }

    void TreeView::applyRename(TreeItem& item, const std::string& text)
    {
        const std::string previous = item.getText();
        item.setText(text);

        if(onRenamed)
            onRenamed(item, previous);
    }

    void TreeView::revealItem()
    {
        const size_t index = findRow(std::exchange(m_reveal, nullptr));

        if(index >= m_rows.size())
            return;

        const float view = getSize().y;
        const float top = static_cast<float>(index) * m_rowHeight;
        const float above = m_area->getScroll() - top;
        const float below = top + m_rowHeight - m_area->getScroll() - view;

        if(std::max(above, below) > m_rowHeight * 2.0f)
            m_area->setScroll(top - (view - m_rowHeight) * 0.5f);
        else if(above > 0.0f)
            m_area->setScroll(top);
        else if(below > 0.0f)
            m_area->setScroll(m_area->getScroll() + below);
    }
} //namespace vlx::ui
