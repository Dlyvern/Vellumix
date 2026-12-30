#ifndef VLX_EDITOR_LIST_PICKER_HPP
#define VLX_EDITOR_LIST_PICKER_HPP

#include "vellumix/ui/popup.hpp"

#include <cstddef>
#include <string>

namespace vlx::ui
{
    class TextField;
    class TreeItem;
    class TreeView;
} //namespace vlx::ui

namespace vlx::editor
{
    class ListPicker : public ui::Popup
    {
    protected:
        static constexpr float k_defaultWidth = 280.0f;

        explicit ListPicker(std::string searchText, float width = k_defaultWidth);

        virtual void fill() = 0;
        virtual void pick(size_t index) = 0;

        ui::TreeItem& addItem(std::string text, bool isSelected);
        ui::TreeView& getList();

        void onOpened() override;
        bool onKeyPress(const ui::KeyEvent& event) override;

    private:
        ui::TreeItem* findFirstMatch() const;

        ui::TextField* m_search{nullptr};
        ui::TreeView* m_list{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_LIST_PICKER_HPP
