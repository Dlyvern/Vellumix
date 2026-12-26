#ifndef VLX_UI_TITLE_BAR_HPP
#define VLX_UI_TITLE_BAR_HPP

#include "widget.hpp"

#include <string>
#include <vector>

namespace vlx::platform
{
    class Window;
    enum class TitleBarPart;
}

namespace vlx::ui
{
    class MenuBar;

    class TitleBar : public Widget
    {
    public:
        explicit TitleBar(platform::Window& window);
        ~TitleBar() override;

        MenuBar& getMenuBar();
        void setTitle(std::string title);

        void update(float scale);

    protected:
        bool keepsFocus() const override;
        math::Vec2 measure() const override;
        void onLayout() override;
        void onDraw(Canvas& canvas) override;

    private:
        struct State
        {
            platform::TitleBarPart hovered{};
            platform::TitleBarPart pressed{};
            bool focused{true};
            bool maximized{false};

            bool operator==(const State&) const = default;
        };

        static void drawRestoreIcon(Canvas& canvas, math::Vec2 position, Color color);

        platform::TitleBarPart findPart(math::Vec2 position) const;
        float getButtonsWidth() const;
        void drawTitle(Canvas& canvas) const;
        void drawButton(Canvas& canvas, platform::TitleBarPart button, math::Vec2 position, math::Vec2 size) const;

        platform::Window& m_window;
        MenuBar& m_menuBar;
        std::vector<platform::TitleBarPart> m_buttons;
        std::string m_title;
        State m_state;
        float m_scale{1.0f};
    };
} //namespace vlx::ui

#endif //VLX_UI_TITLE_BAR_HPP
