#include "vellumix/ui/text_field.hpp"

#include "utf8.hpp"

#include "vellumix/platform/clipboard.hpp"
#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/key_event.hpp"

#include <algorithm>
#include <cstdint>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_caretWidth = 1.0f;
        constexpr uint8_t k_selectionAlpha = 77;
        constexpr size_t k_maxEdits = 200;

        bool isTypingKey(platform::Key key)
        {
            using platform::Key;

            const bool letterOrDigit = key >= Key::A && key <= Key::Num9;
            const bool symbol = key >= Key::Apostrophe && key <= Key::GraveAccent;
            const bool numpad = key >= Key::Numpad0 && key <= Key::NumpadEqual && key != Key::NumpadEnter;
            return letterOrDigit || symbol || numpad || key == Key::Space;
        }

        bool isPrintable(char32_t character)
        {
            const bool control = character < 0x20 || (character >= 0x7F && character < 0xA0);
            const bool surrogate = character >= 0xD800 && character <= 0xDFFF;
            return !control && !surrogate && character != 0xFFFD && character <= 0x10FFFF;
        }

        std::string clean(std::string_view text)
        {
            std::string result;
            result.reserve(text.size());

            while(!text.empty())
            {
                const char32_t character = takeCharacter(text);

                if(character == U'\n' || character == U'\t')
                    result += ' ';
                else if(isPrintable(character))
                    appendCharacter(result, character);
            }

            return result;
        }
    } //namespace

    TextField::TextField(std::string_view text) : m_text(clean(text)), m_caret(m_text.size()), m_anchor(m_text.size())
    {
        setCursor(platform::CursorShape::Text);
    }

    void TextField::setText(std::string_view text)
    {
        std::string cleaned = clean(text);

        if(cleaned == m_text)
            return;

        m_text = std::move(cleaned);
        m_caret = m_anchor = m_text.size();
        forgetEdits();
        requestRedraw();
    }

    void TextField::setPlaceholder(std::string text)
    {
        if(text == m_placeholder)
            return;

        m_placeholder = std::move(text);
        requestRedraw();
    }

    void TextField::setPadding(float padding)
    {
        if(padding == m_padding)
            return;

        m_padding = padding;
        requestRedraw();
    }

    void TextField::selectAll()
    {
        m_anchor = 0;
        m_caret = m_text.size();
        m_canMerge = false;
        requestRedraw();
    }

    const std::string& TextField::getText() const
    {
        return m_text;
    }

    const std::string& TextField::getPlaceholder() const
    {
        return m_placeholder;
    }

    std::string TextField::getSelectedText() const
    {
        return m_text.substr(getSelectionStart(), getSelectionEnd() - getSelectionStart());
    }

    bool TextField::isFocused() const
    {
        return m_focused;
    }

    math::Vec2 TextField::measure() const
    {
        return {200.0f, 32.0f};
    }

    void TextField::onDraw(Canvas& canvas)
    {
        const math::Vec2 size = getSize();
        const Theme& theme = getTheme();

        Color border = theme.border;

        if(m_focused)
            border = theme.accent;
        else if(m_hovered)
            border = theme.borderHovered;

        canvas.drawRect({}, size, theme.frame, theme.fieldRadius);
        canvas.drawBorder({}, size, border, 1.0f, theme.fieldRadius);

        const Font* font = getFont();

        if(!font)
            return;

        updateScroll(*font);

        const float lineHeight = font->getLineHeight();
        const math::Vec2 position(m_padding - m_scroll, (size.y - lineHeight) * 0.5f);
        const auto getX = [&](size_t index)
        {
            return position.x + font->measure(std::string_view(m_text).substr(0, index)).x;
        };

        canvas.pushClip({m_padding - 1.0f, 0.0f}, {size.x - m_padding * 2.0f + 2.0f, size.y});

        if(m_focused && m_caret != m_anchor)
        {
            const float start = getX(getSelectionStart());
            Color selection = theme.accent;
            selection.a = k_selectionAlpha;

            canvas.drawRect({start, position.y}, {getX(getSelectionEnd()) - start, lineHeight}, selection);
        }

        if(m_text.empty())
            canvas.drawText(*font, position, m_placeholder, theme.textDim);
        else
            canvas.drawText(*font, position, m_text, isEnabled() ? theme.text : theme.textDim);

        if(m_focused)
            canvas.drawRect({getX(m_caret), position.y}, {k_caretWidth, lineHeight}, theme.text);

        canvas.popClip();
    }

    void TextField::onMouseEnter()
    {
        m_hovered = true;
        requestRedraw();
    }

    void TextField::onMouseLeave()
    {
        m_hovered = false;
        requestRedraw();
    }

    void TextField::onMouseMove(math::Vec2 position)
    {
        if(m_dragging)
            moveCaret(findPosition(position.x), true);
    }

    void TextField::onMousePress(math::Vec2 position)
    {
        m_dragging = true;
        moveCaret(findPosition(position.x), false);
    }

    void TextField::onMouseRelease(bool inside)
    {
        m_dragging = false;
    }

    void TextField::onDoubleClick(math::Vec2 position)
    {
        m_dragging = false;

        const size_t clicked = findPosition(position.x);
        const size_t before = clicked > 0 ? m_text.rfind(' ', clicked - 1) : std::string::npos;

        m_anchor = before == std::string::npos ? 0 : before + 1;
        m_caret = std::min(m_text.find(' ', clicked), m_text.size());
        m_canMerge = false;
        requestRedraw();
    }

    bool TextField::acceptsFocus() const
    {
        return true;
    }

    void TextField::onFocusGained()
    {
        m_focused = true;
        selectAll();
    }

    void TextField::onFocusLost()
    {
        m_focused = false;
        forgetEdits();
        requestRedraw();
    }

    void TextField::onText(std::u32string_view text)
    {
        std::string typed;

        for(const char32_t character : text)
            if(isPrintable(character))
                appendCharacter(typed, character);

        if(!typed.empty())
            replaceSelection(EditKind::Typing, typed);
    }

    bool TextField::onKeyPress(const KeyEvent& event)
    {
        using platform::Key;

        if(event.control && onShortcut(event))
            return true;

        const bool hasSelection = m_caret != m_anchor;

        switch(event.key)
        {
            case Key::Backspace:
                erase(getPrevious(m_caret));
                return true;

            case Key::Delete:
                erase(getNext(m_caret));
                return true;

            case Key::Left:
                moveCaret(hasSelection && !event.shift ? getSelectionStart() : getPrevious(m_caret), event.shift);
                return true;

            case Key::Right:
                moveCaret(hasSelection && !event.shift ? getSelectionEnd() : getNext(m_caret), event.shift);
                return true;

            case Key::Home:
                moveCaret(0, event.shift);
                return true;

            case Key::End:
                moveCaret(m_text.size(), event.shift);
                return true;

            case Key::Enter:
            case Key::NumpadEnter:
                if(!onSubmitted)
                    return false;

                if(!event.repeated)
                {
                    forgetEdits();
                    onSubmitted(std::string(m_text));
                }

                return true;

            default:
                return !event.control && isTypingKey(event.key);
        }
    }

    bool TextField::onShortcut(const KeyEvent& event)
    {
        using platform::Key;

        switch(event.key)
        {
            case Key::A:
                selectAll();
                return true;

            case Key::C:
            case Key::X:
                if(m_caret == m_anchor)
                    return true;

                platform::setClipboardText(getSelectedText());

                if(event.key == Key::X)
                    replaceSelection(EditKind::Other, {});

                return true;

            case Key::V:
                if(const std::string text = clean(platform::getClipboardText()); !text.empty())
                    replaceSelection(EditKind::Other, text);

                return true;

            case Key::Y:
            case Key::Z:
                if(m_edits.empty() && m_undoneEdits.empty())
                    return false;

                if(event.key == Key::Y || event.shift)
                    redo();
                else
                    undo();

                return true;

            default:
                return false;
        }
    }

    bool TextField::merge(Edit& last, const Edit& next)
    {
        if(last.kind != next.kind || next.kind == EditKind::Other)
            return false;

        if(next.kind == EditKind::Typing)
        {
            const bool startsWord = last.added.back() == ' ' && next.added.front() != ' ';

            if(startsWord || !next.removed.empty() || next.start != last.start + last.added.size())
                return false;

            last.added += next.added;
            return true;
        }

        if(next.start + next.removed.size() == last.start)
        {
            last.removed.insert(0, next.removed);
            last.start = next.start;
            return true;
        }

        if(next.start != last.start)
            return false;

        last.removed += next.removed;
        return true;
    }

    void TextField::edit(EditKind kind, size_t start, size_t end, std::string_view text)
    {
        Edit next{kind, start, m_text.substr(start, end - start), std::string(text), m_caret, m_anchor};
        replaceText(start, end - start, text);
        m_undoneEdits.clear();

        if(!m_canMerge || !merge(m_edits.back(), next))
            m_edits.push_back(std::move(next));

        if(m_edits.size() > k_maxEdits)
            m_edits.erase(m_edits.begin());

        m_canMerge = true;
        reportChange();
    }

    void TextField::replaceSelection(EditKind kind, std::string_view text)
    {
        edit(kind, getSelectionStart(), getSelectionEnd(), text);
    }

    void TextField::erase(size_t neighbour)
    {
        if(m_caret != m_anchor)
            replaceSelection(EditKind::Other, {});
        else if(neighbour != m_caret)
            edit(EditKind::Erasing, std::min(neighbour, m_caret), std::max(neighbour, m_caret), {});
    }

    void TextField::replaceText(size_t start, size_t count, std::string_view text)
    {
        m_text.replace(start, count, text);
        m_caret = m_anchor = start + text.size();
        requestRedraw();
    }

    void TextField::undo()
    {
        if(m_edits.empty())
            return;

        const Edit& last = m_undoneEdits.emplace_back(std::move(m_edits.back()));
        m_edits.pop_back();
        m_canMerge = false;

        replaceText(last.start, last.added.size(), last.removed);
        m_caret = last.caret;
        m_anchor = last.anchor;
        reportChange();
    }

    void TextField::redo()
    {
        if(m_undoneEdits.empty())
            return;

        const Edit& next = m_edits.emplace_back(std::move(m_undoneEdits.back()));
        m_undoneEdits.pop_back();
        m_canMerge = false;

        replaceText(next.start, next.removed.size(), next.added);
        reportChange();
    }

    void TextField::forgetEdits()
    {
        m_edits.clear();
        m_undoneEdits.clear();
        m_canMerge = false;
    }

    void TextField::reportChange()
    {
        if(onChanged)
            onChanged(std::string(m_text));
    }

    void TextField::moveCaret(size_t position, bool select)
    {
        const size_t anchor = select ? m_anchor : position;

        if(position == m_caret && anchor == m_anchor)
            return;

        m_caret = position;
        m_anchor = anchor;
        m_canMerge = false;
        requestRedraw();
    }

    void TextField::updateScroll(const Font& font)
    {
        if(!m_focused)
        {
            m_scroll = 0.0f;
            return;
        }

        const float width = std::max(getSize().x - m_padding * 2.0f - k_caretWidth, 0.0f);
        const float caret = font.measure(std::string_view(m_text).substr(0, m_caret)).x;
        const float maxScroll = std::max(font.measure(m_text).x - width, 0.0f);

        m_scroll = std::clamp(m_scroll, std::max(caret - width, 0.0f), caret);
        m_scroll = std::min(m_scroll, maxScroll);
    }

    size_t TextField::getSelectionStart() const
    {
        return std::min(m_caret, m_anchor);
    }

    size_t TextField::getSelectionEnd() const
    {
        return std::max(m_caret, m_anchor);
    }

    size_t TextField::getPrevious(size_t position) const
    {
        if(position == 0)
            return 0;

        --position;

        while(position > 0 && (static_cast<uint8_t>(m_text[position]) & 0xC0) == 0x80)
            --position;

        return position;
    }

    size_t TextField::getNext(size_t position) const
    {
        if(position >= m_text.size())
            return m_text.size();

        ++position;

        while(position < m_text.size() && (static_cast<uint8_t>(m_text[position]) & 0xC0) == 0x80)
            ++position;

        return position;
    }

    size_t TextField::findPosition(float x) const
    {
        const Font* font = getFont();

        if(!font)
            return 0;

        float left = m_padding - m_scroll;
        std::string_view rest = m_text;

        while(!rest.empty())
        {
            const size_t position = m_text.size() - rest.size();
            const float advance = font->getGlyph(takeCharacter(rest)).advance;

            if(x < left + advance * 0.5f)
                return position;

            left += advance;
        }

        return m_text.size();
    }
} //namespace vlx::ui
