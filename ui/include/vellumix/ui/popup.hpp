#ifndef VLX_UI_POPUP_HPP
#define VLX_UI_POPUP_HPP

#include "widget.hpp"

#include <functional>
#include <limits>

namespace vlx::ui
{
    class Root;
    class ScrollArea;

    class Popup : public Widget
    {
    public:
        Popup();

        void openAt(math::Vec2 position);
        void openBelow();
        void openBeside();
        void close();

        void setMinWidth(float width);
        void setMaxHeight(float height);

        Widget& getContent();
        float getMinWidth() const;
        float getMaxHeight() const;
        bool isOpen() const;

        std::function<void()> onOpening;
        std::function<void()> onClosed;

    protected:
        virtual void onOpened() {}
        math::Vec2 getMousePosition() const;

        bool isPopup() const override;
        math::Vec2 measure() const override;
        void onLayout() override;
        void onDraw(Canvas& canvas) override;
        bool onScroll(math::Vec2 position, float delta) override;
        bool onRightClick(math::Vec2 position) override;
        bool onKeyPress(const KeyEvent& event) override;

    private:
        friend class Root;

        enum class Placement
        {
            At,
            Below,
            Beside
        };

        Root* findRoot() const;
        void open(Placement placement);
        void arrange(math::Vec2 area);

        ScrollArea* m_area{nullptr};
        Placement m_placement{Placement::At};
        math::Vec2 m_point{0.0f};
        float m_minWidth{0.0f};
        float m_maxHeight{std::numeric_limits<float>::max()};
    };
} //namespace vlx::ui

#endif //VLX_UI_POPUP_HPP
