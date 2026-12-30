#ifndef VLX_UI_DIALOG_HPP
#define VLX_UI_DIALOG_HPP

#include "widget.hpp"

#include <functional>
#include <string>
#include <vector>

namespace vlx::ui
{
    class Button;
    class Label;
    class Panel;

    class Dialog : public Widget
    {
    public:
        explicit Dialog(std::string title);

        void setTitle(std::string title);
        void setText(std::string text);
        void setTitleFont(const Font& font);
        void setWidth(float width);
        void setContentHeight(float height);

        Widget& getContent();
        Button& addButton(std::string text);

        void open();
        void close();
        void cancel();
        bool isOpen() const;

        std::function<void()> onCancelled;

    protected:
        void onLayout() override;
        void onDraw(Canvas& canvas) override;
        bool onScroll(math::Vec2 position, float delta) override;
        bool onRightClick(math::Vec2 position) override;
        bool trapsFocus() const override;
        bool acceptsFocus() const override;
        bool onKeyPress(const KeyEvent& event) override;

    private:
        void arrange();

        Panel* m_panel{nullptr};
        Label* m_title{nullptr};
        Label* m_label{nullptr};
        Widget* m_content{nullptr};
        std::vector<Button*> m_buttons;
        std::string m_text;
        float m_width{420.0f};
        float m_contentHeight{0.0f};
    };
} //namespace vlx::ui

#endif //VLX_UI_DIALOG_HPP
