#ifndef VLX_UI_MENU_BAR_HPP
#define VLX_UI_MENU_BAR_HPP

#include "widget.hpp"

#include <string>
#include <vector>

namespace vlx::ui
{
    class Menu;

    class MenuBar : public Widget
    {
    public:
        MenuBar();

        Menu& addMenu(std::string text);
        Menu* getOpenMenu() const;

    protected:
        bool hostsPopups() const override;
        bool keepsFocus() const override;
        void onDraw(Canvas& canvas) override;
        void onMousePress(math::Vec2 position) override;

    private:
        friend class Menu;
        class Title;

        void openNext(bool backwards);

        std::vector<Title*> m_titles;
    };
} //namespace vlx::ui

#endif //VLX_UI_MENU_BAR_HPP
