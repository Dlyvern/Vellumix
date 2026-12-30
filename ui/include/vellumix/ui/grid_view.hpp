#ifndef VLX_UI_GRID_VIEW_HPP
#define VLX_UI_GRID_VIEW_HPP

#include "bitmap.hpp"
#include "icon_function.hpp"
#include "selection.hpp"
#include "widget.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace vlx::ui
{
    class GridView;
    class RenameField;
    class ScrollArea;

    class GridItem
    {
    public:
        GridItem(GridView& view, std::string text);
        GridItem(const GridItem&) = delete;
        GridItem& operator=(const GridItem&) = delete;

        void remove();

        void setText(std::string text);
        void setNote(std::string note);
        void setBadge(std::string badge);
        void setTooltip(std::string tooltip);
        void setIcon(IconFunction icon);
        void setBitmap(std::shared_ptr<const Bitmap> bitmap);
        void setMarked(bool marked);
        void setProgress(std::optional<float> progress);
        void setId(uint64_t id);

        const std::string& getText() const;
        const std::string& getNote() const;
        const std::string& getBadge() const;
        const std::string& getTooltip() const;
        IconFunction getIcon() const;
        const Bitmap* getBitmap() const;
        std::optional<float> getProgress() const;
        uint64_t getId() const;
        bool isMarked() const;

    private:
        GridView& m_view;
        std::string m_text;
        std::string m_note;
        std::string m_badge;
        std::string m_tooltip;
        std::shared_ptr<const Bitmap> m_bitmap;
        IconFunction m_icon{nullptr};
        std::optional<float> m_progress;
        uint64_t m_id{0};
        bool m_marked{false};
    };

    class GridView : public Widget
    {
    public:
        GridView();

        GridItem& addItem(std::string text);
        void clear();

        void setSelected(GridItem* item);
        void setSelection(const std::vector<GridItem*>& items);
        void selectAll();
        void startRename(GridItem& item);

        void setTileSize(float size);
        void setFilter(std::function<bool(const GridItem&)> filter);
        void setMultiSelect(bool multiSelect);

        GridItem* getSelected() const;
        std::vector<GridItem*> getSelection() const;
        bool isSelected(const GridItem& item) const;
        float getTileSize() const;
        size_t getItemCount() const;
        GridItem& getItem(size_t index) const;
        size_t getMatchCount();
        std::vector<GridItem*> getVisibleItems();
        bool isFiltered() const;
        bool isMultiSelect() const;

        std::function<void(GridItem*)> onSelected;
        std::function<void(GridItem&)> onActivated;
        std::function<void(GridItem*, math::Vec2)> onMenuRequested;

        std::function<bool(const GridItem&)> canRename;
        std::function<void(GridItem&, const std::string&)> onRenamed;

        std::function<void(const std::vector<GridItem*>&, DragData&)> onDragStarted;
        std::function<bool(const DragData&, GridItem*)> canDrop;
        std::function<void(const DragData&, GridItem*)> onDropped;

    protected:
        math::Vec2 measure() const override;
        void onLayout() override;

        bool acceptsFocus() const override;
        void onFocusGained() override;
        void onFocusLost() override;
        bool onKeyPress(const KeyEvent& event) override;

    private:
        friend class GridItem;
        class Tiles;

        void invalidate();
        void remove(GridItem& item);
        void updateShown();
        void updateGrid();
        size_t findShown(const GridItem* item) const;
        std::pair<size_t, size_t> findVisible() const;
        void pick(GridItem* item, Modifiers modifiers);
        void pickShown(size_t index, bool extend);
        void reportSelection();
        void finishRename(bool accept);
        void applyRename(GridItem& item, const std::string& text);
        void revealItem();
        math::Vec2 getTileExtent() const;

        std::vector<std::unique_ptr<GridItem>> m_items;
        std::vector<GridItem*> m_shown;
        std::function<bool(const GridItem&)> m_filter;
        ScrollArea* m_area{nullptr};
        Tiles* m_tiles{nullptr};
        RenameField* m_renameField{nullptr};
        Selection<GridItem> m_selection;
        GridItem* m_renamed{nullptr};
        GridItem* m_reveal{nullptr};
        size_t m_columns{1};
        float m_rowHeight{0.0f};
        float m_tileSize{96.0f};
        size_t m_topItem{0};
        float m_topOffset{0.0f};
        float m_topScroll{0.0f};
        bool m_hasNotes{false};
        bool m_shownChanged{true};
        bool m_multiSelect{false};
        bool m_focused{false};
    };
} //namespace vlx::ui

#endif //VLX_UI_GRID_VIEW_HPP
