#include "vellumix/ui/menu_bar.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/menu.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_titleHeight = 24.0f;
        constexpr float k_titlePadding = 10.0f;
        constexpr float k_gap = 2.0f;
        constexpr math::Vec2 k_padding(6.0f, 4.0f);
    } //namespace

    class MenuBar::Title : public Widget
    {
    public:
        Title(MenuBar& bar, std::string text) : m_bar(bar), m_menu(add<Menu>()), m_text(std::move(text))
        {

        }

        Menu& getMenu()
        {
            return m_menu;
        }

    protected:
        math::Vec2 measure() const override
        {
            const Font* font = getFont();
            return {font ? font->measure(m_text).x + k_titlePadding * 2.0f : 0.0f, k_titleHeight};
        }

        void onDraw(Canvas& canvas) override
        {
            const Theme& theme = getTheme();
            const Font* font = getFont();

            if(m_menu.isOpen() || (m_hovered && !m_bar.getOpenMenu()))
                canvas.drawRect({}, getSize(), theme.frameHovered, theme.fieldRadius);

            if(font)
                canvas.drawText(*font, (getSize() - font->measure(m_text)) * 0.5f, m_text, isEnabled() ? theme.text : theme.textDim);
        }

        void onMouseEnter() override
        {
            m_hovered = true;
            requestRedraw();

            if(m_bar.getOpenMenu() && !m_menu.isOpen())
                m_menu.openBelow();
        }

        void onMouseLeave() override
        {
            m_hovered = false;
            requestRedraw();
        }

        void onMousePress(math::Vec2 position) override
        {
            if(m_menu.isOpen())
                m_menu.close();
            else
                m_menu.openBelow();
        }

    private:
        MenuBar& m_bar;
        Menu& m_menu;
        std::string m_text;
        bool m_hovered{false};
    };

    MenuBar::MenuBar()
    {
        setLayout({Direction::Row, k_gap, k_padding});
    }

    Menu& MenuBar::addMenu(std::string text)
    {
        auto& title = add<Title>(*this, std::move(text));
        m_titles.push_back(&title);

        Menu& menu = title.getMenu();
        menu.m_bar = this;
        return menu;
    }

    Menu* MenuBar::getOpenMenu() const
    {
        for(Title* title : m_titles)
            if(title->getMenu().isOpen())
                return &title->getMenu();

        return nullptr;
    }

    bool MenuBar::hostsPopups() const
    {
        return true;
    }

    bool MenuBar::keepsFocus() const
    {
        return true;
    }

    void MenuBar::onDraw(Canvas& canvas)
    {
        const Theme& theme = getTheme();
        const math::Vec2 size = getSize();

        canvas.drawRect({}, size, theme.popup);
        canvas.drawRect({0.0f, size.y - 1.0f}, {size.x, 1.0f}, theme.border);
    }

    void MenuBar::onMousePress(math::Vec2 position)
    {
        if(Menu* menu = getOpenMenu())
            menu->close();
    }

    void MenuBar::openNext(bool backwards)
    {
        const auto open = std::ranges::find_if(m_titles, [](Title* title) { return title->getMenu().isOpen(); });

        if(open == m_titles.end())
            return;

        const size_t count = m_titles.size();
        const auto current = static_cast<size_t>(open - m_titles.begin());

        for(size_t i = 1; i < count; ++i)
        {
            Title& title = *m_titles[(current + (backwards ? count - i : i)) % count];

            if(!title.isEnabled() || !title.isVisible())
                continue;

            title.getMenu().openBelow();
            title.getMenu().selectFrom(0, false);
            return;
        }
    }
} //namespace vlx::ui
