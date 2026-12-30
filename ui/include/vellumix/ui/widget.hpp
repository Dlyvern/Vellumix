#ifndef VLX_UI_WIDGET_HPP
#define VLX_UI_WIDGET_HPP

#include "drag_data.hpp"
#include "layout.hpp"
#include "modifiers.hpp"
#include "shortcut.hpp"
#include "theme.hpp"

#include <chrono>
#include <concepts>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "vellumix/math/math.hpp"

namespace vlx::platform
{
    enum class CursorShape;
}

namespace vlx::ui
{
    class Action;
    class Canvas;
    class Font;
    struct KeyEvent;

    class Widget
    {
    public:
        Widget();
        virtual ~Widget();
        Widget(const Widget&) = delete;
        Widget& operator=(const Widget&) = delete;

        template<std::derived_from<Widget> T, typename... Args>
        T& add(Args&&... args)
        {
            auto child = std::make_unique<T>(std::forward<Args>(args)...);
            T& result = *child;
            addChild(std::move(child));
            return result;
        }

        Action& addAction(std::string text, Shortcut shortcut = {});
        void removeAction(const Action& action);

        void deleteLater();
        virtual void requestRedraw();
        virtual void requestLayout();
        void requestFocus();
        void raise();
        void scrollIntoView();

        void setPosition(math::Vec2 position);
        void setSize(math::Vec2 size);
        void setVisible(bool visible);
        void setEnabled(bool enabled);
        void setFont(const Font& font);
        void setTheme(const Theme& theme);
        void setTooltip(std::string text);
        void setCursor(platform::CursorShape cursor);
        void setIgnoresMouse(bool ignoresMouse);

        void setLayout(const Layout& layout);
        void setStretch(float stretch);
        void setFloating(bool floating);

        math::Vec2 getPreferredSize() const;
        Widget* getParent() const;
        const std::string& getTooltip() const;
        platform::CursorShape getCursor() const;
        math::Vec2 getPosition() const;
        math::Vec2 getRootPosition() const;
        math::Vec2 getSize() const;
        bool isVisible() const;
        bool isEnabled() const;
        bool containsFocus() const;
        const Font* getFont() const;
        const Theme& getTheme() const;
        const std::vector<std::unique_ptr<Action>>& getActions() const;

    protected:
        static void place(Widget& child, math::Vec2 position, math::Vec2 size);

        void startTimer(std::chrono::milliseconds delay);
        void stopTimer();
        virtual void onTimer() {}

        virtual bool isPopup() const { return false; }
        virtual bool hostsPopups() const { return false; }
        virtual math::Vec2 measure() const;
        virtual void onLayout();
        virtual bool clipsChildren() const { return false; }

        virtual void onDraw(Canvas& canvas) {}
        virtual Modifiers getModifiers() const;
        virtual bool onScroll(math::Vec2 position, float delta) { return false; }
        virtual void onMouseEnter() {}
        virtual void onMouseLeave() {}
        virtual void onMouseMove(math::Vec2 position) {}
        virtual void onMousePress(math::Vec2 position) {}
        virtual void onMouseRelease(bool inside) {}
        virtual void onDoubleClick(math::Vec2 position) {}
        virtual bool onRightClick(math::Vec2 position) { return false; }
        virtual bool onMiddlePress(math::Vec2 position) { return false; }
        virtual void onMiddleMove(math::Vec2 position) {}
        virtual void onMiddleRelease() {}
        virtual void onReveal(math::Vec2 position, math::Vec2 size) {}

        void stopDrag();
        virtual std::optional<DragData> onDragStart(math::Vec2 position) { return std::nullopt; }
        virtual void onDragEnd(bool dropped) {}
        virtual bool onDragOver(const DragData& data, math::Vec2 position) { return false; }
        virtual void onDragLeave() {}
        virtual void onDrop(const DragData& data, math::Vec2 position) {}
        virtual bool onDragScroll(math::Vec2 position) { return false; }

        virtual bool trapsFocus() const { return false; }
        virtual bool keepsFocus() const { return false; }
        virtual bool acceptsFocus() const { return false; }
        virtual bool acceptsTabFocus() const { return acceptsFocus(); }
        virtual void onFocusGained() {}
        virtual void onFocusLost() {}
        virtual void onText(std::u32string_view text) {}
        virtual bool onKeyPress(const KeyEvent& event) { return false; }

    private:
        friend class Root;

        virtual const Widget* getFocused() const;
        virtual void setFocused(Widget* widget);
        virtual void setTimer(Widget& widget, std::optional<std::chrono::milliseconds> delay);
        virtual void reveal(Widget& widget);
        virtual void stopDragFrom(Widget& source);
        bool runAction(const Shortcut& shortcut, bool repeated);
        void addChild(std::unique_ptr<Widget> child);
        void resetLayout();
        std::vector<Widget*> getLayoutChildren() const;

        Widget* m_parent{nullptr};
        const Font* m_font{nullptr};
        std::unique_ptr<const Theme> m_theme;
        std::string m_tooltip;
        platform::CursorShape m_cursor{};
        std::vector<std::unique_ptr<Action>> m_actions;
        std::vector<std::unique_ptr<Widget>> m_children;
        math::Vec2 m_position{0.0f};
        math::Vec2 m_size{0.0f};
        math::Vec2 m_wantedSize{0.0f};
        mutable std::optional<math::Vec2> m_naturalSize;
        std::optional<Layout> m_layout;
        float m_stretch{0.0f};
        bool m_floating{false};
        bool m_visible{true};
        bool m_enabled{true};
        bool m_ignoresMouse{false};
        bool m_deleteLater{false};
        bool m_needsLayout{true};
    };
} //namespace vlx::ui

#endif //VLX_UI_WIDGET_HPP