#include "vellumix/ui/menu.hpp"

#include "icons.hpp"

#include "vellumix/ui/action.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/key_event.hpp"
#include "vellumix/ui/menu_bar.hpp"
#include "vellumix/ui/separator.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_itemHeight = 28.0f;
        constexpr float k_textLeft = 28.0f;
        constexpr float k_padding = 12.0f;
        constexpr float k_shortcutGap = 32.0f;
        constexpr float k_arrowSpace = 16.0f;
        constexpr math::Vec2 k_separatorPadding(8.0f, 4.0f);
        constexpr std::chrono::milliseconds k_submenuDelay{200};
    } //namespace

    MenuItem::MenuItem(Menu& owner, std::string text, std::string shortcut) : m_owner(owner), m_text(std::move(text)), m_shortcut(std::move(shortcut))
    {

    }

    MenuItem::~MenuItem()
    {
        if(m_action)
            std::erase(m_action->m_items, this);
    }

    void MenuItem::setText(std::string text)
    {
        if(text == m_text)
            return;

        m_text = std::move(text);
        requestLayout();
    }

    void MenuItem::setShortcut(std::string shortcut)
    {
        if(shortcut == m_shortcut)
            return;

        m_shortcut = std::move(shortcut);
        requestLayout();
    }

    void MenuItem::setChecked(bool checked)
    {
        if(checked == m_checked)
            return;

        m_checked = checked;
        requestRedraw();
    }

    const std::string& MenuItem::getText() const
    {
        return m_text;
    }

    const std::string& MenuItem::getShortcut() const
    {
        return m_shortcut;
    }

    bool MenuItem::isChecked() const
    {
        return m_checked;
    }

    math::Vec2 MenuItem::measure() const
    {
        const Font* font = getFont();

        if(!font)
            return {0.0f, k_itemHeight};

        float width = k_textLeft + font->measure(m_text).x + k_padding;

        if(!m_shortcut.empty())
            width += k_shortcutGap + font->measure(m_shortcut).x;

        if(m_menu)
            width += k_arrowSpace;

        return {width, k_itemHeight};
    }

    void MenuItem::onDraw(Canvas& canvas)
    {
        const Theme& theme = getTheme();
        const math::Vec2 size = getSize();

        if(m_owner.getCurrent() == this)
            canvas.drawRect({}, size, theme.frameHovered, theme.fieldRadius);

        if(m_checked)
            drawTick(canvas, {k_textLeft * 0.5f, size.y * 0.5f}, isEnabled() ? theme.accent : theme.textDim);

        if(m_menu)
            drawArrowRight(canvas, {size.x - k_padding, size.y * 0.5f}, theme.textDim);

        const Font* font = getFont();

        if(!font)
            return;

        const float top = (size.y - font->getLineHeight()) * 0.5f;
        canvas.drawText(*font, {k_textLeft, top}, m_text, isEnabled() ? theme.text : theme.textDim);

        if(!m_shortcut.empty())
            canvas.drawText(*font, {size.x - k_padding - font->measure(m_shortcut).x, top}, m_shortcut, theme.textDim);
    }

    void MenuItem::onMouseMove(math::Vec2 position)
    {
        m_owner.hover(*this);
    }

    void MenuItem::onMousePress(math::Vec2 position)
    {
        if(m_menu)
            m_owner.activate(*this);
    }

    void MenuItem::onMouseRelease(bool inside)
    {
        if(inside && !m_menu)
            m_owner.activate(*this);
    }

    void MenuItem::setAction(Action& action)
    {
        m_action = &action;
        action.m_items.push_back(this);
        showAction();
    }

    void MenuItem::showAction()
    {
        setText(m_action->getText());
        setShortcut(m_action->getShortcutText());
        setChecked(m_action->isChecked());
        setEnabled(m_action->isEnabled());
    }

    Menu::Menu()
    {
        getContent().setLayout({Direction::Column});
    }

    MenuItem& Menu::addItem(std::string text, std::string shortcut)
    {
        auto& item = getContent().add<MenuItem>(*this, std::move(text), std::move(shortcut));
        m_items.push_back(&item);
        m_rows.push_back(&item);
        return item;
    }

    MenuItem& Menu::addItem(Action& action)
    {
        MenuItem& item = addItem(action.getText());
        item.setAction(action);
        return item;
    }

    Menu& Menu::addMenu(std::string text)
    {
        MenuItem& item = addItem(std::move(text));
        item.m_menu = &item.add<Menu>();
        item.m_menu->m_parentItem = &item;
        return *item.m_menu;
    }

    void Menu::addSeparator()
    {
        auto& row = getContent().add<Widget>();
        row.setLayout({Direction::Column, 0.0f, k_separatorPadding});
        row.add<Separator>();
        m_rows.push_back(&row);
    }

    void Menu::clear()
    {
        for(Widget* row : m_rows)
            row->deleteLater();

        m_rows.clear();
        m_items.clear();
        m_current = nullptr;
    }

    void Menu::setCurrent(MenuItem& item)
    {
        m_current = &item;
        item.scrollIntoView();
        requestRedraw();
    }

    const MenuItem* Menu::getCurrent() const
    {
        return m_current;
    }

    void Menu::onOpened()
    {
        m_current = nullptr;
        m_mouse = getMousePosition();
    }

    void Menu::onTimer()
    {
        if(!isOpen())
            return;

        for(const MenuItem* item : m_items)
            if(item->m_menu && item != m_current)
                item->m_menu->close();

        openCurrentMenu();
    }

    bool Menu::onKeyPress(const KeyEvent& event)
    {
        using platform::Key;

        switch(event.key)
        {
            case Key::Down:
                selectNext(false);
                return true;

            case Key::Up:
                selectNext(true);
                return true;

            case Key::Home:
                selectFrom(0, false);
                return true;

            case Key::End:
                selectFrom(m_items.size() - 1, true);
                return true;

            case Key::Left:
                if(m_parentItem)
                    close();
                else if(!event.repeated)
                    openNeighbour(true);

                return true;

            case Key::Right:
            case Key::Enter:
            case Key::NumpadEnter:
            case Key::Space:
                if(event.repeated)
                    return true;

                if(m_current && m_current->m_menu)
                {
                    openCurrentMenu();
                    m_current->m_menu->selectFrom(0, false);
                }
                else if(event.key == Key::Right)
                {
                    openNeighbour(false);
                }
                else if(m_current)
                {
                    activate(*m_current);
                }

                return true;

            default:
                return Popup::onKeyPress(event);
        }
    }

    Menu& Menu::getTop()
    {
        Menu* top = this;

        while(top->m_parentItem)
            top = &top->m_parentItem->m_owner;

        return *top;
    }

    void Menu::hover(MenuItem& item)
    {
        const math::Vec2 mouse = getMousePosition();

        if(mouse == m_mouse)
            return;

        m_mouse = mouse;

        for(MenuItem* parent = m_parentItem; parent; parent = parent->m_owner.m_parentItem)
        {
            parent->m_owner.m_current = parent;
            parent->m_owner.m_mouse = mouse;
            parent->m_owner.stopTimer();
        }

        if(&item == m_current)
            return;

        m_current = &item;
        startTimer(k_submenuDelay);
        requestRedraw();
    }

    void Menu::activate(MenuItem& item)
    {
        if(!item.isEnabled())
            return;

        m_current = &item;

        if(item.m_menu)
        {
            openCurrentMenu();
            return;
        }

        getTop().close();

        if(item.m_action)
            item.m_action->trigger();

        if(item.onClicked)
            item.onClicked();
    }

    void Menu::openCurrentMenu()
    {
        if(m_current && m_current->m_menu && m_current->isEnabled() && !m_current->m_menu->isOpen())
            m_current->m_menu->openBeside();
    }

    void Menu::openNeighbour(bool backwards)
    {
        if(MenuBar* bar = getTop().m_bar)
            bar->openNext(backwards);
    }

    void Menu::selectFrom(size_t start, bool backwards)
    {
        const size_t count = m_items.size();

        for(size_t i = 0; i < count; ++i)
        {
            const size_t offset = backwards ? count - i : i;
            MenuItem& item = *m_items[(start + offset) % count];

            if(item.isEnabled() && item.isVisible())
            {
                setCurrent(item);
                return;
            }
        }
    }

    void Menu::selectNext(bool backwards)
    {
        if(m_items.empty())
            return;

        const auto current = std::ranges::find(m_items, m_current);
        const size_t count = m_items.size();

        if(current == m_items.end())
        {
            selectFrom(backwards ? count - 1 : 0, backwards);
            return;
        }

        const auto index = static_cast<size_t>(current - m_items.begin());
        selectFrom(index + (backwards ? count - 1 : 1), backwards);
    }
} //namespace vlx::ui
