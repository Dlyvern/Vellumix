#ifndef VLX_UI_ROOT_HPP
#define VLX_UI_ROOT_HPP

#include "widget.hpp"

#include "vellumix/platform/input.hpp"

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vlx::ui
{
    class Dialog;
    class Popup;
    class Tooltip;

    class Root : public Widget
    {
    public:
        Root();
        ~Root() override;

        void handleInput(const platform::Input& input, float scale = 1.0f);
        void draw(Canvas& canvas);
        void closePopups();
        Dialog* findOpenDialog();

        void requestRedraw() override;
        void requestLayout() override;
        bool needsRedraw() const;
        double getSecondsUntilUpdate() const;
        platform::CursorShape getCurrentCursor() const;

    protected:
        Modifiers getModifiers() const override;

    private:
        friend class Popup;
        using Clock = std::chrono::steady_clock;

        struct Timer
        {
            Widget* widget{nullptr};
            Clock::time_point time;
        };

        static const Widget* findPopup(const Widget* widget);
        static Modifiers readModifiers(const platform::Input& input);
        static Widget* findAt(Widget& widget, math::Vec2 point);
        static Widget* findFocusTrap(Widget& widget);
        static math::Vec2 toLocal(const Widget& widget, math::Vec2 point);
        static bool isReachable(const Widget& widget);
        static void layoutTree(Widget& widget);
        static void drawTree(Widget& widget, Canvas& canvas, math::Vec2 origin);
        static void collectFocusable(Widget& widget, std::vector<Widget*>& result);

        void openPopup(Popup& popup);
        void closePopup(Popup& popup);
        void closePopupsAbove(const Widget* widget);
        void closeTopPopup();
        void closeUnreachablePopups();
        Widget* findTarget(const platform::Input& input);
        Widget* findPopupHost() const;
        Widget& findKeyReceiver();

        void updateLayout();
        void runTimers();
        bool scrollAt(Widget* target, float delta);
        void focusAt(Widget* target);
        void press(Widget& target);
        void rightClick(Widget& target);
        void pressMiddle(const platform::Input& input);
        bool isHolding() const;
        void moveFocus(bool backwards);
        void reveal(Widget& widget) override;
        const Widget* getFocused() const override;
        void setFocused(Widget* widget) override;
        void setTimer(Widget& widget, std::optional<std::chrono::milliseconds> delay) override;
        void stopDragFrom(Widget& source) override;
        void startDrag(Widget& source);
        void dragOver(Widget* target);
        bool scrollForDrag(Widget* target);
        void finishDrag(bool drops);
        void drawDrag(Canvas& canvas) const;
        void setHovered(Widget* widget);
        void handleKeys(const platform::Input& input);
        bool sendKey(const KeyEvent& event);
        void updateTooltip(bool mouseMoved);
        void hideTooltip();
        void forget(const Widget& widget);
        void deleteMarked(Widget& widget);

        std::vector<Popup*> m_popups;
        std::vector<Timer> m_timers;
        std::unique_ptr<Tooltip> m_tooltipWidget;
        std::optional<Clock::time_point> m_tooltipTime;
        Widget* m_tooltipOwner{nullptr};
        std::string m_tooltipText;
        Widget* m_hovered{nullptr};
        Widget* m_pressed{nullptr};
        Widget* m_rightPressed{nullptr};
        Widget* m_middlePressed{nullptr};
        Widget* m_focused{nullptr};
        Widget* m_lastClicked{nullptr};
        Widget* m_dragSource{nullptr};
        Widget* m_dropTarget{nullptr};
        std::shared_ptr<const DragData> m_drag;
        std::optional<Clock::time_point> m_dragScrollTime;
        Clock::time_point m_lastClickTime;
        math::Vec2 m_lastClickPosition{0.0f};
        math::Vec2 m_mouse{0.0f};
        Modifiers m_modifiers;
        bool m_canStartDrag{false};
        bool m_needsRedraw{true};
    };
} //namespace vlx::ui

#endif //VLX_UI_ROOT_HPP
