#include "vellumix/ui/number_field.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/key_event.hpp"
#include "vellumix/ui/text_field.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <optional>
#include <system_error>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_padding = 10.0f;
        constexpr float k_minPadding = 4.0f;
        constexpr float k_dragThreshold = 3.0f;
        constexpr int k_maxDecimals = 6;
        constexpr std::u32string_view k_numberStart = U"0123456789+-.,";

        float roundTo(float value, int decimals)
        {
            const double scale = std::pow(10.0, decimals);
            return static_cast<float>(std::round(value * scale) / scale);
        }

        std::string_view trim(std::string_view text)
        {
            const size_t first = text.find_first_not_of(' ');

            if(first == std::string_view::npos)
                return {};

            return text.substr(first, text.find_last_not_of(' ') - first + 1);
        }

        std::optional<float> parse(std::string_view typed, std::string_view suffix)
        {
            std::string_view text = trim(typed);
            suffix = trim(suffix);

            if(!suffix.empty() && text.ends_with(suffix))
                text = trim(text.substr(0, text.size() - suffix.size()));

            if(text.starts_with('+'))
                text.remove_prefix(1);

            std::string number(text);
            std::ranges::replace(number, ',', '.');

            float value = 0.0f;
            const char* end = number.data() + number.size();
            const auto [stop, error] = std::from_chars(number.data(), end, value);

            if(error != std::errc{} || stop != end || !std::isfinite(value))
                return std::nullopt;

            return value;
        }
    } //namespace

    class NumberField::Editor : public TextField
    {
    public:
        Editor(NumberField& owner, const std::string& text) : TextField(text), m_owner(owner), m_startText(text)
        {

        }

        bool wasEdited() const
        {
            return getText() != m_startText;
        }

        using TextField::onText;

    protected:
        void onFocusLost() override
        {
            TextField::onFocusLost();
            m_owner.stopTyping(true);
        }

        bool onKeyPress(const KeyEvent& event) override
        {
            using platform::Key;

            const bool enter = event.key == Key::Enter || event.key == Key::NumpadEnter;

            if(!enter && event.key != Key::Escape)
                return TextField::onKeyPress(event);

            if(!event.repeated)
            {
                m_owner.stopTyping(enter);
                m_owner.requestFocus();
            }

            return true;
        }

    private:
        NumberField& m_owner;
        std::string m_startText;
    };

    NumberField::NumberField(float value)
    {
        setCursor(platform::CursorShape::ResizeHorizontal);
        setValue(value);
    }

    void NumberField::setValue(float value)
    {
        if(!std::isfinite(value))
            return;

        value = std::clamp(value, m_min, m_max);

        if(value == m_value)
            return;

        m_value = value;
        requestRedraw();
    }

    void NumberField::setRange(float min, float max)
    {
        if(!std::isfinite(min) || !std::isfinite(max))
            return;

        m_min = min;
        m_max = std::max(min, max);
        setValue(m_value);
    }

    void NumberField::setSpeed(float unitsPerPoint)
    {
        m_speed = unitsPerPoint;
    }

    void NumberField::setDecimals(int decimals)
    {
        m_decimals = std::clamp(decimals, 0, k_maxDecimals);
        requestRedraw();
    }

    void NumberField::setSuffix(std::string suffix)
    {
        m_suffix = std::move(suffix);
        requestRedraw();
    }

    float NumberField::getValue() const
    {
        return m_value;
    }

    float NumberField::getMin() const
    {
        return m_min;
    }

    float NumberField::getMax() const
    {
        return m_max;
    }

    float NumberField::getSpeed() const
    {
        return m_speed;
    }

    int NumberField::getDecimals() const
    {
        return m_decimals;
    }

    const std::string& NumberField::getSuffix() const
    {
        return m_suffix;
    }

    bool NumberField::isTyping() const
    {
        return m_editor != nullptr;
    }

    math::Vec2 NumberField::measure() const
    {
        return {120.0f, 32.0f};
    }

    void NumberField::onLayout()
    {
        if(m_editor)
            place(*m_editor, {}, getSize());
    }

    void NumberField::onDraw(Canvas& canvas)
    {
        if(m_editor)
            return;

        const Theme& theme = getTheme();
        const math::Vec2 size = getSize();

        Color border = theme.border;

        if(m_focused || m_dragging)
            border = theme.accent;
        else if(m_hovered)
            border = theme.borderHovered;

        canvas.drawRect({}, size, m_hovered || m_dragging ? theme.frameHovered : theme.frame, theme.fieldRadius);
        canvas.drawBorder({}, size, border, 1.0f, theme.fieldRadius);

        const Font* font = getFont();

        if(!font)
            return;

        const float rounded = roundTo(m_value, m_decimals);
        const std::string text = std::format("{:.{}f}", rounded == 0.0f ? 0.0f : rounded, m_decimals);
        const float textWidth = font->measure(text).x;
        const float free = size.x - textWidth - font->measure(m_suffix).x;
        const float padding = std::clamp(std::floor(free * 0.5f), k_minPadding, k_padding);
        const math::Vec2 position(padding, (size.y - font->getLineHeight()) * 0.5f);

        canvas.pushClip({padding, 0.0f}, {std::max(size.x - padding * 2.0f, 0.0f), size.y});
        canvas.drawText(*font, position, text, isEnabled() ? theme.text : theme.textDim);
        canvas.drawText(*font, position + math::Vec2(textWidth, 0.0f), m_suffix, theme.textDim);
        canvas.popClip();
    }

    void NumberField::onMouseEnter()
    {
        m_hovered = true;
        requestRedraw();
    }

    void NumberField::onMouseLeave()
    {
        m_hovered = false;
        requestRedraw();
    }

    void NumberField::onMouseMove(math::Vec2 position)
    {
        if(!m_pressed)
            return;

        if(!m_dragging)
        {
            if(std::abs(position.x - m_dragX) < k_dragThreshold)
                return;

            m_dragging = true;
            m_dragX = position.x;
            m_dragValue = m_value;
            requestRedraw();
            return;
        }

        m_dragValue = std::clamp(m_dragValue + (position.x - m_dragX) * m_speed, m_min, m_max);
        m_dragX = position.x;

        if(change(roundTo(m_dragValue, m_decimals)))
            m_changed = true;
    }

    void NumberField::onMousePress(math::Vec2 position)
    {
        m_pressed = true;
        m_dragging = false;
        m_changed = false;
        m_dragX = position.x;
    }

    void NumberField::onMouseRelease(bool inside)
    {
        m_pressed = false;

        if(!m_dragging)
            return;

        m_dragging = false;
        requestRedraw();

        if(m_changed && onFinished)
            onFinished(m_value);
    }

    void NumberField::onDoubleClick(math::Vec2 position)
    {
        m_pressed = false;
        startTyping();
    }

    bool NumberField::acceptsFocus() const
    {
        return !m_editor;
    }

    void NumberField::onFocusGained()
    {
        m_focused = true;
        requestRedraw();
    }

    void NumberField::onFocusLost()
    {
        m_focused = false;
        requestRedraw();
    }

    void NumberField::onText(std::u32string_view text)
    {
        if(k_numberStart.find(text.front()) == std::u32string_view::npos)
            return;

        startTyping();
        m_editor->onText(text);
    }

    bool NumberField::onKeyPress(const KeyEvent& event)
    {
        using platform::Key;

        if(m_editor || event.repeated || (event.key != Key::Enter && event.key != Key::NumpadEnter))
            return false;

        startTyping();
        return true;
    }

    void NumberField::startTyping()
    {
        if(m_editor)
            return;

        m_editor = &add<Editor>(*this, std::format("{}", m_value));
        m_editor->requestFocus();
    }

    void NumberField::stopTyping(bool keep)
    {
        if(!m_editor)
            return;

        const Editor& editor = *m_editor;
        m_editor->deleteLater();
        m_editor = nullptr;

        if(!keep || !editor.wasEdited())
            return;

        const std::optional<float> value = parse(editor.getText(), m_suffix);

        if(value && change(std::clamp(*value, m_min, m_max)) && onFinished)
            onFinished(m_value);
    }

    bool NumberField::change(float value)
    {
        const float before = m_value;
        setValue(value);

        if(m_value == before)
            return false;

        if(onChanged)
            onChanged(m_value);

        return true;
    }
} //namespace vlx::ui
