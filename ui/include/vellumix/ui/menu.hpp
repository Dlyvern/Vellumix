#ifndef VLX_UI_MENU_HPP
#define VLX_UI_MENU_HPP

#include "popup.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace vlx::ui
{
    class Action;
    class Menu;
    class MenuBar;

    class MenuItem : public Widget
    {
    public:
        MenuItem(Menu& owner, std::string text, std::string shortcut);
        ~MenuItem() override;

        void setText(std::string text);
        void setShortcut(std::string shortcut);
        void setChecked(bool checked);

        const std::string& getText() const;
        const std::string& getShortcut() const;
        bool isChecked() const;

        std::function<void()> onClicked;

    protected:
        math::Vec2 measure() const override;
        void onDraw(Canvas& canvas) override;
        void onMouseMove(math::Vec2 position) override;
        void onMousePress(math::Vec2 position) override;
        void onMouseRelease(bool inside) override;

    private:
        friend class Action;
        friend class Menu;

        void setAction(Action& action);
        void showAction();

        Menu& m_owner;
        Menu* m_menu{nullptr};
        Action* m_action{nullptr};
        std::string m_text;
        std::string m_shortcut;
        bool m_checked{false};
    };

    class Menu : public Popup
    {
    public:
        Menu();

        MenuItem& addItem(std::string text, std::string shortcut = {});
        MenuItem& addItem(Action& action);
        Menu& addMenu(std::string text);
        void addSeparator();
        void clear();

        void setCurrent(MenuItem& item);
        const MenuItem* getCurrent() const;

    protected:
        void onOpened() override;
        void onTimer() override;
        bool onKeyPress(const KeyEvent& event) override;

    private:
        friend class MenuBar;
        friend class MenuItem;

        Menu& getTop();
        void hover(MenuItem& item);
        void activate(MenuItem& item);
        void openCurrentMenu();
        void openNeighbour(bool backwards);
        void selectFrom(size_t start, bool backwards);
        void selectNext(bool backwards);

        MenuBar* m_bar{nullptr};
        MenuItem* m_parentItem{nullptr};
        MenuItem* m_current{nullptr};
        std::vector<MenuItem*> m_items;
        std::vector<Widget*> m_rows;
        math::Vec2 m_mouse{0.0f};
    };
} //namespace vlx::ui

#endif //VLX_UI_MENU_HPP
