#ifndef VLX_UI_TEXT_FIELD_HPP
#define VLX_UI_TEXT_FIELD_HPP

#include "widget.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::ui
{
    class TextField : public Widget
    {
    public:
        explicit TextField(std::string_view text = {});

        void setText(std::string_view text);
        void setPlaceholder(std::string text);
        void setPadding(float padding);
        void selectAll();

        const std::string& getText() const;
        const std::string& getPlaceholder() const;
        std::string getSelectedText() const;
        bool isFocused() const;

        std::function<void(const std::string&)> onChanged;
        std::function<void(const std::string&)> onSubmitted;

    protected:
        math::Vec2 measure() const override;
        void onDraw(Canvas& canvas) override;
        void onMouseEnter() override;
        void onMouseLeave() override;
        void onMouseMove(math::Vec2 position) override;
        void onMousePress(math::Vec2 position) override;
        void onMouseRelease(bool inside) override;
        void onDoubleClick(math::Vec2 position) override;

        bool acceptsFocus() const override;
        void onFocusGained() override;
        void onFocusLost() override;
        void onText(std::u32string_view text) override;
        bool onKeyPress(const KeyEvent& event) override;

    private:
        enum class EditKind
        {
            Typing,
            Erasing,
            Other
        };

        struct Edit
        {
            EditKind kind{EditKind::Other};
            size_t start{0};
            std::string removed;
            std::string added;
            size_t caret{0};
            size_t anchor{0};
        };

        static bool merge(Edit& last, const Edit& next);

        bool onShortcut(const KeyEvent& event);
        void edit(EditKind kind, size_t start, size_t end, std::string_view text);
        void replaceSelection(EditKind kind, std::string_view text);
        void erase(size_t neighbour);
        void replaceText(size_t start, size_t count, std::string_view text);
        void undo();
        void redo();
        void forgetEdits();
        void reportChange();
        void moveCaret(size_t position, bool select);
        void updateScroll(const Font& font);

        size_t getSelectionStart() const;
        size_t getSelectionEnd() const;
        size_t getPrevious(size_t position) const;
        size_t getNext(size_t position) const;
        size_t findPosition(float x) const;

        std::string m_text;
        std::string m_placeholder;
        std::vector<Edit> m_edits;
        std::vector<Edit> m_undoneEdits;
        size_t m_caret{0};
        size_t m_anchor{0};
        float m_padding{10.0f};
        float m_scroll{0.0f};
        bool m_hovered{false};
        bool m_focused{false};
        bool m_dragging{false};
        bool m_canMerge{false};
    };
} //namespace vlx::ui

#endif //VLX_UI_TEXT_FIELD_HPP
