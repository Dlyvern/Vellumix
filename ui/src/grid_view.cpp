#include "vellumix/ui/grid_view.hpp"

#include "rename_field.hpp"
#include "shorten.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/key_event.hpp"
#include "vellumix/ui/scroll_area.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_padding = 6.0f;
        constexpr float k_gap = 6.0f;
        constexpr float k_barSpace = 16.0f;
        constexpr float k_iconPart = 0.45f;
        constexpr float k_markSize = 2.0f;
        constexpr float k_badgeMargin = 4.0f;
        constexpr math::Vec2 k_badgePadding(4.0f, 1.0f);
        constexpr float k_progressMargin = 6.0f;
        constexpr float k_progressHeight = 4.0f;
        constexpr float k_minTileSize = 24.0f;
        constexpr float k_maxTileSize = 512.0f;
        constexpr float k_minRenameWidth = 100.0f;
        constexpr float k_renameMargin = 2.0f;
        constexpr uint8_t k_unfocusedAlpha = 128;
    } //namespace

    GridItem::GridItem(GridView& view, std::string text) : m_view(view), m_text(std::move(text))
    {

    }

    void GridItem::remove()
    {
        m_view.remove(*this);
    }

    void GridItem::setText(std::string text)
    {
        if(text == m_text)
            return;

        m_text = std::move(text);

        if(m_view.isFiltered())
            m_view.invalidate();
        else
            m_view.requestRedraw();
    }

    void GridItem::setNote(std::string note)
    {
        if(note == m_note)
            return;

        const bool changesHeight = note.empty() != m_note.empty();
        m_note = std::move(note);

        if(changesHeight)
            m_view.invalidate();
        else
            m_view.requestRedraw();
    }

    void GridItem::setBadge(std::string badge)
    {
        if(badge == m_badge)
            return;

        m_badge = std::move(badge);
        m_view.requestRedraw();
    }

    void GridItem::setTooltip(std::string tooltip)
    {
        m_tooltip = std::move(tooltip);
    }

    void GridItem::setIcon(IconFunction icon)
    {
        if(icon == m_icon)
            return;

        m_icon = icon;
        m_view.requestRedraw();
    }

    void GridItem::setBitmap(std::shared_ptr<const Bitmap> bitmap)
    {
        if(bitmap == m_bitmap)
            return;

        m_bitmap = std::move(bitmap);
        m_view.requestRedraw();
    }

    void GridItem::setMarked(bool marked)
    {
        if(marked == m_marked)
            return;

        m_marked = marked;
        m_view.requestRedraw();
    }

    void GridItem::setProgress(std::optional<float> progress)
    {
        if(progress)
            progress = std::isfinite(*progress) ? std::clamp(*progress, 0.0f, 1.0f) : 0.0f;

        if(progress == m_progress)
            return;

        m_progress = progress;
        m_view.requestRedraw();
    }

    void GridItem::setId(uint64_t id)
    {
        m_id = id;
    }

    const std::string& GridItem::getText() const
    {
        return m_text;
    }

    const std::string& GridItem::getNote() const
    {
        return m_note;
    }

    const std::string& GridItem::getBadge() const
    {
        return m_badge;
    }

    const std::string& GridItem::getTooltip() const
    {
        return m_tooltip;
    }

    IconFunction GridItem::getIcon() const
    {
        return m_icon;
    }

    const Bitmap* GridItem::getBitmap() const
    {
        return m_bitmap.get();
    }

    std::optional<float> GridItem::getProgress() const
    {
        return m_progress;
    }

    uint64_t GridItem::getId() const
    {
        return m_id;
    }

    bool GridItem::isMarked() const
    {
        return m_marked;
    }

    class GridView::Tiles : public Widget
    {
    public:
        explicit Tiles(GridView& grid) : m_grid(grid)
        {

        }

        void forget(const GridItem& item)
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
            setTooltip({});
            requestRedraw();
        }

    protected:
        math::Vec2 measure() const override
        {
            m_grid.updateShown();

            const size_t rows = (m_grid.m_shown.size() + m_grid.m_columns - 1) / m_grid.m_columns;
            return {0.0f, std::max(static_cast<float>(rows) * m_grid.m_rowHeight - k_gap, 0.0f)};
        }

        void onLayout() override
        {
            const Font* font = getFont();
            const size_t index = m_grid.m_renamed ? m_grid.findShown(m_grid.m_renamed) : m_grid.m_shown.size();

            if(!font || index >= m_grid.m_shown.size())
                return;

            const math::Vec2 name = getTilePosition(index) + math::Vec2(k_padding, m_grid.m_tileSize + k_padding * 2.0f);
            const float width = std::max(m_grid.m_tileSize + RenameField::k_padding * 2.0f, k_minRenameWidth);
            const float left = std::max(std::min(name.x - RenameField::k_padding, getSize().x - width), 0.0f);

            place(*m_grid.m_renameField, {left, name.y - k_renameMargin}, {width, std::ceil(font->getLineHeight()) + k_renameMargin * 2.0f});
        }

        void onDraw(Canvas& canvas) override
        {
            const Font* font = getFont();

            if(!font)
                return;

            const auto [first, end] = m_grid.findVisible();
            const std::optional<size_t> hovered = m_hovered ? findIndexAt(m_mouse) : std::nullopt;

            for(size_t i = first; i < end; ++i)
                drawTile(canvas, *font, i, i == hovered);

            if(m_dropPosition)
                drawDropTarget(canvas, findIndexAt(*m_dropPosition));
        }

        void onMouseEnter() override
        {
            m_hovered = true;
            requestRedraw();
        }

        void onMouseLeave() override
        {
            clearHover();
        }

        void onMouseMove(math::Vec2 position) override
        {
            m_mouse = position;
            m_hovered = true;

            const GridItem* item = findItemAt(position);
            setTooltip(item ? item->getTooltip() : std::string());
            requestRedraw();
        }

        void onMousePress(math::Vec2 position) override
        {
            GridItem* item = findItemAt(position);
            m_modifiers = m_grid.m_multiSelect ? getModifiers() : Modifiers{};
            m_grabbed = item;
            m_picksOnRelease = item && (m_grid.onDragStarted || m_grid.m_selection.contains(item));

            if(item && !m_picksOnRelease)
                m_grid.pick(item, m_modifiers);
            else if(!item && !m_modifiers.control && !m_modifiers.shift)
                m_grid.pick(nullptr, {});
        }

        void onMouseRelease(bool inside) override
        {
            if(m_dragging)
                return;

            GridItem* item = std::exchange(m_grabbed, nullptr);

            if(item && inside && m_picksOnRelease)
                m_grid.pick(item, m_modifiers);
        }

        void onDoubleClick(math::Vec2 position) override
        {
            GridItem* item = findItemAt(position);

            if(item && !m_modifiers.control && !m_modifiers.shift && m_grid.onActivated)
                m_grid.onActivated(*item);
        }

        bool onRightClick(math::Vec2 position) override
        {
            m_grid.finishRename(true);

            GridItem* item = findItemAt(position);

            if(item && !m_grid.m_selection.contains(item))
                m_grid.pick(item, {});
            else if(item && m_grid.m_selection.setCurrent(*item))
                m_grid.reportSelection();

            if(!m_grid.onMenuRequested)
                return false;

            m_grid.onMenuRequested(item ? m_grid.m_selection.getCurrent() : nullptr, position + getRootPosition() - m_grid.getRootPosition());
            return true;
        }

        std::optional<DragData> onDragStart(math::Vec2 position) override
        {
            if(!m_grabbed || !m_grid.onDragStarted)
                return std::nullopt;

            const std::vector<GridItem*> items = m_grid.isSelected(*m_grabbed) ? m_grid.getSelection() : std::vector{m_grabbed};
            m_dragged = items;

            DragData data;
            data.text = items.size() > 1 ? std::to_string(items.size()) + " items" : items.front()->getText();
            data.icon = m_grabbed->getIcon();
            m_grid.onDragStarted(items, data);

            if(!m_grabbed || !data.value.has_value())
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
            GridItem* target = findItemAt(position);
            const bool isItself = target && isDragged(*target);
            const bool accepts = !isItself && m_grid.canDrop && m_grid.canDrop(data, target);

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
            if(m_grid.onDropped)
                m_grid.onDropped(data, findItemAt(position));
        }

    private:
        bool isDragged(const GridItem& item) const
        {
            return std::ranges::find(m_dragged, &item) != m_dragged.end();
        }

        math::Vec2 getTilePosition(size_t index) const
        {
            const auto column = static_cast<float>(index % m_grid.m_columns);
            const auto row = static_cast<float>(index / m_grid.m_columns);
            return {column * (m_grid.getTileExtent().x + k_gap), row * m_grid.m_rowHeight};
        }

        std::optional<size_t> findIndexAt(math::Vec2 position) const
        {
            m_grid.updateShown();

            if(position.x < 0.0f || position.y < 0.0f || m_grid.m_rowHeight <= 0.0f)
                return std::nullopt;

            const math::Vec2 extent = m_grid.getTileExtent();
            const auto column = static_cast<size_t>(position.x / (extent.x + k_gap));
            const auto row = static_cast<size_t>(position.y / m_grid.m_rowHeight);
            const size_t index = row * m_grid.m_columns + column;

            if(column >= m_grid.m_columns || index >= m_grid.m_shown.size())
                return std::nullopt;

            const math::Vec2 local = position - getTilePosition(index);
            return local.x < extent.x && local.y < extent.y ? std::optional(index) : std::nullopt;
        }

        GridItem* findItemAt(math::Vec2 position) const
        {
            const std::optional<size_t> index = findIndexAt(position);
            return index ? m_grid.m_shown[*index] : nullptr;
        }

        void drawTile(Canvas& canvas, const Font& font, size_t index, bool hovered)
        {
            const Theme& theme = getTheme();
            const GridItem& item = *m_grid.m_shown[index];
            const math::Vec2 position = getTilePosition(index);
            const math::Vec2 picture = position + k_padding;
            const float size = m_grid.m_tileSize;

            if(m_grid.isSelected(item))
            {
                Color color = theme.framePressed;
                color.a = m_grid.m_focused || m_grid.m_renamed ? color.a : k_unfocusedAlpha;
                canvas.drawRect(position, m_grid.getTileExtent(), color, theme.radius);
            }
            else if(hovered)
            {
                canvas.drawRect(position, m_grid.getTileExtent(), theme.frameHovered, theme.radius);
            }

            canvas.drawRect(picture, math::Vec2(size), theme.frame, theme.fieldRadius);

            if(item.getBitmap())
                canvas.drawBitmapFitted(*item.getBitmap(), picture, math::Vec2(size), theme.fieldRadius);
            else if(item.getIcon())
                item.getIcon()(canvas, picture + size * 0.5f, size * k_iconPart, isEnabled() ? theme.accent : theme.textDim);

            if(item.isMarked())
                canvas.drawBorder(picture, math::Vec2(size), theme.accent, k_markSize, theme.fieldRadius);

            if(!item.getBadge().empty())
                drawBadge(canvas, font, picture, item.getBadge());

            if(item.getProgress())
                drawProgress(canvas, picture, *item.getProgress());

            const math::Vec2 name = picture + math::Vec2(0.0f, size + k_padding);
            canvas.drawText(font, name, shorten(font, item.getText(), size, Elide::End), isEnabled() ? theme.text : theme.textDim);

            if(!item.getNote().empty())
                canvas.drawText(font, name + math::Vec2(0.0f, font.getLineHeight()), shorten(font, item.getNote(), size, Elide::End), theme.textDim);
        }

        void drawBadge(Canvas& canvas, const Font& font, math::Vec2 picture, const std::string& badge)
        {
            const Theme& theme = getTheme();
            const float width = m_grid.m_tileSize - (k_badgeMargin + k_badgePadding.x) * 2.0f;
            const std::string text = shorten(font, badge, width, Elide::End);
            const math::Vec2 position = picture + k_badgeMargin;

            canvas.drawRect(position, font.measure(text) + k_badgePadding * 2.0f, theme.accent, theme.fieldRadius);
            canvas.drawText(font, position + k_badgePadding, text, theme.frame);
        }

        void drawProgress(Canvas& canvas, math::Vec2 picture, float progress)
        {
            const Theme& theme = getTheme();
            const math::Vec2 size(m_grid.m_tileSize - k_progressMargin * 2.0f, k_progressHeight);
            const math::Vec2 position = picture + math::Vec2(k_progressMargin, m_grid.m_tileSize - k_progressMargin - k_progressHeight);

            canvas.drawRect(position, size, theme.border, k_progressHeight * 0.5f);

            if(progress <= 0.0f)
                return;

            canvas.pushClip(position, {size.x * progress, size.y});
            canvas.drawRect(position, size, theme.accent, k_progressHeight * 0.5f);
            canvas.popClip();
        }

        void drawDropTarget(Canvas& canvas, std::optional<size_t> index)
        {
            const Theme& theme = getTheme();

            if(index)
                canvas.drawBorder(getTilePosition(*index), m_grid.getTileExtent(), theme.accent, k_markSize, theme.radius);
            else
                canvas.drawBorder({0.0f, std::round(m_grid.m_area->getScroll())}, {getSize().x, m_grid.m_area->getSize().y}, theme.accent, 1.0f, theme.radius);
        }

        GridView& m_grid;
        GridItem* m_grabbed{nullptr};
        std::vector<GridItem*> m_dragged;
        Modifiers m_modifiers;
        math::Vec2 m_mouse{0.0f};
        std::optional<math::Vec2> m_dropPosition;
        bool m_picksOnRelease{false};
        bool m_hovered{false};
        bool m_dragging{false};
    };

    GridView::GridView()
    {
        m_area = &add<ScrollArea>();
        m_area->getContent().setLayout({Direction::Column});
        m_tiles = &m_area->getContent().add<Tiles>(*this);
        m_tiles->setStretch(1.0f);

        m_renameField = &m_tiles->add<RenameField>();
        m_renameField->onFinished = [this](bool accept) { finishRename(accept); };
    }

    GridItem& GridView::addItem(std::string text)
    {
        m_items.push_back(std::make_unique<GridItem>(*this, std::move(text)));
        invalidate();
        return *m_items.back();
    }

    void GridView::clear()
    {
        m_tiles->release();
        finishRename(false);
        m_selection.clear();
        m_reveal = nullptr;
        m_items.clear();
        m_area->setScroll(0.0f);
        invalidate();
    }

    void GridView::setSelected(GridItem* item)
    {
        if(!m_selection.selectOnly(item))
            return;

        m_reveal = item;
        requestLayout();
    }

    void GridView::setSelection(const std::vector<GridItem*>& items)
    {
        setSelected(items.empty() ? nullptr : items.back());

        if(m_multiSelect && m_selection.selectAll(items))
            requestRedraw();
    }

    void GridView::selectAll()
    {
        updateShown();

        if(m_multiSelect && m_selection.selectAll(m_shown))
            requestRedraw();
    }

    void GridView::startRename(GridItem& item)
    {
        if(&item == m_renamed || (canRename && !canRename(item)))
            return;

        GridItem* previous = std::exchange(m_renamed, &item);
        const std::optional<std::string> text = previous ? m_renameField->finish() : std::nullopt;

        m_reveal = &item;
        requestLayout();
        m_renameField->start(item.getText());

        if(text)
            applyRename(*previous, *text);
    }

    void GridView::setTileSize(float size)
    {
        if(!std::isfinite(size))
            return;

        size = std::round(std::clamp(size, k_minTileSize, k_maxTileSize));

        if(size == m_tileSize)
            return;

        m_tileSize = size;
        requestLayout();
    }

    void GridView::setFilter(std::function<bool(const GridItem&)> filter)
    {
        m_filter = std::move(filter);
        m_reveal = getSelected();
        invalidate();
    }

    void GridView::setMultiSelect(bool multiSelect)
    {
        if(multiSelect == m_multiSelect)
            return;

        m_multiSelect = multiSelect;

        if(!multiSelect && m_selection.selectOnly(getSelected()))
            requestRedraw();
    }

    GridItem* GridView::getSelected() const
    {
        if(m_selection.contains(m_selection.getCurrent()))
            return m_selection.getCurrent();

        const std::vector<GridItem*> items = getSelection();
        return items.empty() ? nullptr : items.front();
    }

    std::vector<GridItem*> GridView::getSelection() const
    {
        std::vector<GridItem*> result;

        for(const auto& item : m_items)
        {
            if(result.size() == m_selection.getCount())
                break;

            if(isSelected(*item))
                result.push_back(item.get());
        }

        return result;
    }

    bool GridView::isSelected(const GridItem& item) const
    {
        return m_selection.contains(&item);
    }

    float GridView::getTileSize() const
    {
        return m_tileSize;
    }

    size_t GridView::getItemCount() const
    {
        return m_items.size();
    }

    GridItem& GridView::getItem(size_t index) const
    {
        return *m_items[index];
    }

    size_t GridView::getMatchCount()
    {
        updateShown();
        return m_shown.size();
    }

    std::vector<GridItem*> GridView::getVisibleItems()
    {
        updateShown();

        const auto [first, end] = findVisible();
        return {m_shown.begin() + static_cast<std::ptrdiff_t>(first), m_shown.begin() + static_cast<std::ptrdiff_t>(end)};
    }

    bool GridView::isFiltered() const
    {
        return m_filter != nullptr;
    }

    bool GridView::isMultiSelect() const
    {
        return m_multiSelect;
    }

    math::Vec2 GridView::measure() const
    {
        return {300.0f, 200.0f};
    }

    void GridView::onLayout()
    {
        place(*m_area, {}, getSize());
        updateShown();
        updateGrid();

        if(m_renamed && findShown(m_renamed) >= m_shown.size())
            finishRename(false);

        if(m_reveal && getSize().y > 0.0f)
            revealItem();
    }

    bool GridView::acceptsFocus() const
    {
        return true;
    }

    void GridView::onFocusGained()
    {
        m_focused = true;
        requestRedraw();
    }

    void GridView::onFocusLost()
    {
        m_focused = false;
        requestRedraw();
    }

    bool GridView::onKeyPress(const KeyEvent& event)
    {
        using platform::Key;

        updateShown();

        if(m_shown.empty())
            return false;

        if(event.control)
        {
            if(!m_multiSelect || event.key != Key::A)
                return false;

            if(m_selection.selectAll(m_shown))
                reportSelection();

            return true;
        }

        const size_t last = m_shown.size() - 1;
        const size_t current = findShown(m_selection.getCurrent() ? m_selection.getCurrent() : getSelected());
        const bool found = current <= last;
        const size_t rows = m_rowHeight > 0.0f ? static_cast<size_t>(getSize().y / m_rowHeight) : 1;
        const size_t page = std::max<size_t>(rows, 1) * m_columns;

        const auto moveBack = [&](size_t count)
        {
            if(!found)
                pickShown(0, event.shift);
            else if(current >= count)
                pickShown(current - count, event.shift);
            else
                pickShown(current % m_columns, event.shift);
        };

        const auto moveForward = [&](size_t count)
        {
            if(!found)
                pickShown(0, event.shift);
            else if(current + count <= last)
                pickShown(current + count, event.shift);
            else
                pickShown(current / m_columns == last / m_columns ? current : last, event.shift);
        };

        switch(event.key)
        {
            case Key::Left:
                pickShown(found && current > 0 ? current - 1 : 0, event.shift);
                return true;

            case Key::Right:
                pickShown(found ? std::min(current + 1, last) : 0, event.shift);
                return true;

            case Key::Up:
                moveBack(m_columns);
                return true;

            case Key::Down:
                moveForward(m_columns);
                return true;

            case Key::PageUp:
                moveBack(page);
                return true;

            case Key::PageDown:
                moveForward(page);
                return true;

            case Key::Home:
                pickShown(0, event.shift);
                return true;

            case Key::End:
                pickShown(last, event.shift);
                return true;

            case Key::Enter:
            case Key::NumpadEnter:
                if(!found || !isSelected(*m_shown[current]) || !onActivated)
                    return false;

                if(!event.repeated)
                    onActivated(*m_shown[current]);

                return true;

            case Key::F2:
                if(!found || !isSelected(*m_shown[current]) || !onRenamed)
                    return false;

                startRename(*m_shown[current]);
                return true;

            default:
                return false;
        }
    }

    void GridView::invalidate()
    {
        m_shown.clear();
        m_shownChanged = true;
        m_tiles->requestLayout();
    }

    void GridView::remove(GridItem& item)
    {
        m_selection.forget(item);
        m_tiles->forget(item);

        if(m_reveal == &item)
            m_reveal = nullptr;

        if(m_renamed == &item)
            finishRename(false);

        invalidate();
        m_items.erase(std::ranges::find(m_items, &item, &std::unique_ptr<GridItem>::get));
    }

    void GridView::updateShown()
    {
        if(!m_shownChanged)
            return;

        m_shownChanged = false;
        m_hasNotes = false;
        m_shown.clear();

        for(const auto& item : m_items)
        {
            m_hasNotes |= !item->getNote().empty();

            if(!m_filter || m_filter(*item))
                m_shown.push_back(item.get());
        }
    }

    void GridView::updateGrid()
    {
        const float scroll = m_area->getScroll();

        if(scroll != m_topScroll && m_rowHeight > 0.0f)
        {
            const float row = std::floor(scroll / m_rowHeight);
            m_topItem = static_cast<size_t>(row) * m_columns;
            m_topOffset = scroll / m_rowHeight - row;
            m_topScroll = scroll;
        }

        const math::Vec2 extent = getTileExtent();
        const float width = getSize().x - k_barSpace + k_gap;
        const size_t columns = std::max<size_t>(static_cast<size_t>(std::max(width, 0.0f) / (extent.x + k_gap)), 1);
        const float rowHeight = extent.y + k_gap;

        if(columns == m_columns && rowHeight == m_rowHeight)
            return;

        m_columns = columns;
        m_rowHeight = rowHeight;
        m_tiles->requestLayout();

        const size_t rows = (m_shown.size() + m_columns - 1) / m_columns;
        const float maxScroll = std::max(static_cast<float>(rows) * m_rowHeight - k_gap - getSize().y, 0.0f);
        const float top = (static_cast<float>(m_topItem / m_columns) + m_topOffset) * m_rowHeight;

        m_topScroll = std::min(top, maxScroll);
        m_area->setScroll(m_topScroll);
    }

    size_t GridView::findShown(const GridItem* item) const
    {
        return static_cast<size_t>(std::ranges::find(m_shown, item) - m_shown.begin());
    }

    std::pair<size_t, size_t> GridView::findVisible() const
    {
        if(m_rowHeight <= 0.0f)
            return {0, 0};

        const auto firstRow = static_cast<size_t>(m_area->getScroll() / m_rowHeight);
        const auto rows = static_cast<size_t>(m_area->getSize().y / m_rowHeight) + 2;
        const size_t end = std::min((firstRow + rows) * m_columns, m_shown.size());
        return {std::min(firstRow * m_columns, end), end};
    }

    void GridView::pick(GridItem* item, Modifiers modifiers)
    {
        bool changed = false;

        if(item && modifiers.shift)
            changed = m_selection.selectRange(*item, m_shown, modifiers.control);
        else if(item && modifiers.control)
            changed = m_selection.toggle(*item);
        else
            changed = m_selection.selectOnly(item);

        if(changed)
            reportSelection();
    }

    void GridView::pickShown(size_t index, bool extend)
    {
        GridItem* item = m_shown[index];

        m_tiles->clearHover();
        m_reveal = item;
        requestLayout();
        pick(item, {.shift = extend && m_multiSelect});
    }

    void GridView::reportSelection()
    {
        requestRedraw();

        if(onSelected)
            onSelected(getSelected());
    }

    void GridView::finishRename(bool accept)
    {
        GridItem* item = std::exchange(m_renamed, nullptr);

        if(!item)
            return;

        const std::optional<std::string> text = m_renameField->finish();

        if(m_renameField->isFocused())
            requestFocus();

        if(accept && text)
            applyRename(*item, *text);
    }

    void GridView::applyRename(GridItem& item, const std::string& text)
    {
        const std::string previous = item.getText();
        item.setText(text);

        if(onRenamed)
            onRenamed(item, previous);
    }

    void GridView::revealItem()
    {
        const size_t index = findShown(std::exchange(m_reveal, nullptr));

        if(index >= m_shown.size())
            return;

        const float view = getSize().y;
        const float height = m_rowHeight - k_gap;
        const float top = static_cast<float>(index / m_columns) * m_rowHeight;
        const float above = m_area->getScroll() - top;
        const float below = top + height - m_area->getScroll() - view;

        if(std::max(above, below) > m_rowHeight * 2.0f)
            m_area->setScroll(top - (view - height) * 0.5f);
        else if(above > 0.0f || height > view)
            m_area->setScroll(top);
        else if(below > 0.0f)
            m_area->setScroll(m_area->getScroll() + below);
    }

    math::Vec2 GridView::getTileExtent() const
    {
        const Font* font = getFont();
        const float line = font ? font->getLineHeight() : 0.0f;
        const float text = m_hasNotes ? line * 2.0f : line;

        return {m_tileSize + k_padding * 2.0f, std::ceil(m_tileSize + k_padding * 3.0f + text)};
    }
} //namespace vlx::ui
