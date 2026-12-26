#ifndef VLX_UI_COMBO_BOX_HPP
#define VLX_UI_COMBO_BOX_HPP

#include "widget.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace vlx::ui
{
    class Menu;

    class ComboBox : public Widget
    {
    public:
        void addItem(std::string text);
        void setItems(std::vector<std::string> items);
        void setSelected(size_t index);

        size_t getSelected() const;
        const std::string& getSelectedText() const;
        size_t getItemCount() const;
        bool isOpen() const;

        std::function<void(size_t)> onSelected;

    protected:
        math::Vec2 measure() const override;
        void onDraw(Canvas& canvas) override;
        void onMouseEnter() override;
        void onMouseLeave() override;
        void onMousePress(math::Vec2 position) override;

        bool acceptsFocus() const override;
        void onFocusGained() override;
        void onFocusLost() override;
        bool onKeyPress(const KeyEvent& event) override;

    private:
        void open();
        void choose(size_t index);

        std::vector<std::string> m_items;
        Menu* m_menu{nullptr};
        size_t m_selected{0};
        bool m_hovered{false};
        bool m_focused{false};
    };
} //namespace vlx::ui

#endif //VLX_UI_COMBO_BOX_HPP
