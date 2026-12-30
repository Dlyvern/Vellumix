#ifndef VLX_UI_TREE_VIEW_HPP
#define VLX_UI_TREE_VIEW_HPP

#include "bitmap.hpp"
#include "icon_function.hpp"
#include "selection.hpp"
#include "widget.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace vlx::ui
{
    class RenameField;
    class ScrollArea;
    class TreeView;

    class TreeItem
    {
    public:
        TreeItem(TreeView& view, TreeItem* parent, std::string text);
        TreeItem(const TreeItem&) = delete;
        TreeItem& operator=(const TreeItem&) = delete;

        TreeItem& addItem(std::string text);
        void remove();

        void setParent(TreeItem* parent);
        void setIndex(size_t index);
        void setText(std::string text);
        void setIcon(IconFunction icon);
        void setBitmap(std::shared_ptr<const Bitmap> bitmap);
        void setDim(bool dim);
        void setOpen(bool open);
        void setId(uint64_t id);

        TreeItem* getParent() const;
        size_t getChildCount() const;
        TreeItem& getChild(size_t index) const;
        const std::string& getText() const;
        IconFunction getIcon() const;
        const Bitmap* getBitmap() const;
        uint64_t getId() const;
        bool isDim() const;
        bool isOpen() const;
        bool isInside(const TreeItem& item) const;

    private:
        friend class TreeView;

        std::unique_ptr<TreeItem> detach();

        TreeView& m_view;
        TreeItem* m_parent{nullptr};
        std::vector<std::unique_ptr<TreeItem>> m_children;
        std::string m_text;
        IconFunction m_icon{nullptr};
        std::shared_ptr<const Bitmap> m_bitmap;
        uint64_t m_id{0};
        bool m_dim{false};
        bool m_open{false};
    };

    class TreeView : public Widget
    {
    public:
        TreeView();

        TreeItem& addItem(std::string text);
        void removeItems(const std::vector<TreeItem*>& items);
        void sortItems(TreeItem* parent, const std::function<bool(const TreeItem&, const TreeItem&)>& isBefore);
        void clear();

        void setSelected(TreeItem* item);
        void setSelection(const std::vector<TreeItem*>& items);
        void selectAll();
        void startRename(TreeItem& item);

        void setFilter(std::function<bool(const TreeItem&)> filter);
        void setMultiSelect(bool multiSelect);
        void setMovable(bool movable);
        void setCountsVisible(bool visible);
        void setRowHeight(float height);

        TreeItem* getSelected() const;
        std::vector<TreeItem*> getSelection() const;
        std::vector<TreeItem*> getTopSelection() const;
        bool isSelected(const TreeItem& item) const;
        size_t getItemCount() const;
        TreeItem& getItem(size_t index) const;
        size_t getMatchCount();
        std::vector<TreeItem*> getVisibleItems();
        float getRowHeight() const;
        bool isFiltered() const;
        bool isMultiSelect() const;
        bool isMovable() const;

        std::function<void(TreeItem*)> onSelected;
        std::function<void(TreeItem&)> onActivated;
        std::function<void(const std::vector<TreeItem*>&)> onMoved;
        std::function<void(TreeItem*, math::Vec2)> onMenuRequested;

        std::function<bool(const TreeItem&)> canRename;
        std::function<void(TreeItem&, const std::string&)> onRenamed;

        std::function<void(const std::vector<TreeItem*>&, DragData&)> onDragStarted;
        std::function<bool(const DragData&, TreeItem*)> canDrop;
        std::function<void(const DragData&, TreeItem*)> onDropped;

    protected:
        math::Vec2 measure() const override;
        void onLayout() override;

        bool acceptsFocus() const override;
        void onFocusGained() override;
        void onFocusLost() override;
        bool onKeyPress(const KeyEvent& event) override;

    private:
        friend class TreeItem;
        class List;

        struct Row
        {
            TreeItem* item{nullptr};
            int depth{0};
            bool isOpen{false};
            bool isMatch{true};
        };

        void invalidate();
        void forget(const TreeItem& item);
        void updateRows();
        bool addRow(TreeItem& item, int depth);
        size_t findRow(const TreeItem* item) const;
        std::pair<size_t, size_t> findVisible() const;
        std::vector<TreeItem*> getMatches(const TreeItem* extra = nullptr) const;
        void collectSelection(const TreeItem& parent, bool topOnly, std::vector<TreeItem*>& result) const;
        void openParents(const TreeItem& item);
        void pick(TreeItem* item, Modifiers modifiers);
        void pickRow(size_t index, bool extend);
        void reportSelection();
        void finishRename(bool accept);
        void applyRename(TreeItem& item, const std::string& text);
        void revealItem();

        static constexpr float k_defaultRowHeight = 24.0f;

        std::unique_ptr<TreeItem> m_root;
        std::vector<Row> m_rows;
        std::function<bool(const TreeItem&)> m_filter;
        ScrollArea* m_area{nullptr};
        List* m_list{nullptr};
        RenameField* m_renameField{nullptr};
        Selection<TreeItem> m_selection;
        TreeItem* m_renamed{nullptr};
        TreeItem* m_reveal{nullptr};
        size_t m_matchCount{0};
        float m_rowHeight{k_defaultRowHeight};
        bool m_rowsChanged{true};
        bool m_multiSelect{false};
        bool m_movable{false};
        bool m_hasDropRow{false};
        bool m_countsVisible{false};
        bool m_focused{false};
    };
} //namespace vlx::ui

#endif //VLX_UI_TREE_VIEW_HPP
