#include "vellumix/ui/color_picker.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"
#include "vellumix/ui/key_event.hpp"
#include "vellumix/ui/label.hpp"
#include "vellumix/ui/number_field.hpp"
#include "vellumix/ui/popup.hpp"
#include "vellumix/ui/text_field.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

namespace vlx::ui
{
    namespace
    {
        constexpr float k_padding = 7.0f;
        constexpr float k_sampleSize = 18.0f;
        constexpr float k_sampleGap = 8.0f;

        constexpr float k_popupGap = 8.0f;
        constexpr float k_labelGap = 6.0f;
        constexpr float k_fieldWidth = 52.0f;
        constexpr float k_hexLabelWidth = 28.0f;
        constexpr math::Vec2 k_squareSize(200.0f, 150.0f);
        constexpr float k_hueWidth = 18.0f;

        constexpr float k_markerRadius = 6.0f;
        constexpr float k_hueMarkerHeight = 6.0f;
        constexpr float k_keyStep = 0.01f;
        constexpr float k_hueKeyStep = 1.0f;

        constexpr float k_maxHue = 360.0f;
        constexpr float k_hueSector = 60.0f;
        constexpr int k_hueSectors = 6;
        constexpr float k_channelMax = 255.0f;

        uint8_t toChannel(float value)
        {
            return static_cast<uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * k_channelMax));
        }

        Color toColor(float hue, float saturation, float value)
        {
            const auto getChannel = [&](float offset)
            {
                const float position = std::fmod(offset + hue / k_hueSector, static_cast<float>(k_hueSectors));
                return toChannel(value - value * saturation * std::clamp(std::min(position, 4.0f - position), 0.0f, 1.0f));
            };

            return {getChannel(5.0f), getChannel(3.0f), getChannel(1.0f), 255};
        }

        std::string toHex(Color color)
        {
            return std::format("#{:02X}{:02X}{:02X}", color.r, color.g, color.b);
        }

        std::optional<Color> parseHex(std::string_view text)
        {
            std::string digits;

            for(const char character : text)
                if(character != ' ' && character != '#')
                    digits += character;

            if(digits.size() == 3)
                digits = {digits[0], digits[0], digits[1], digits[1], digits[2], digits[2]};

            if(digits.size() != 6)
                return std::nullopt;

            uint32_t rgb = 0;
            const char* end = digits.data() + digits.size();
            const auto [stop, error] = std::from_chars(digits.data(), end, rgb, 16);

            if(error != std::errc{} || stop != end)
                return std::nullopt;

            return Color::fromHex(rgb);
        }
    } //namespace

    class ColorPicker::Square : public Widget
    {
    public:
        explicit Square(ColorPicker& picker) : m_picker(picker)
        {

        }

    protected:
        math::Vec2 measure() const override
        {
            return k_squareSize;
        }

        void onDraw(Canvas& canvas) override
        {
            const Theme& theme = getTheme();
            const math::Vec2 size = getSize();
            const int lines = static_cast<int>(size.y);

            for(int i = 0; i < lines; ++i)
            {
                const float value = 1.0f - (static_cast<float>(i) + 0.5f) / static_cast<float>(lines);
                const Color from = toColor(m_picker.m_hue, 0.0f, value);
                const Color to = toColor(m_picker.m_hue, 1.0f, value);

                canvas.drawGradient({0.0f, static_cast<float>(i)}, {size.x, 1.0f}, from, to, Direction::Row);
            }

            if(m_focused)
                canvas.drawBorder({}, size, theme.accent);

            const math::Vec2 center = math::Vec2(m_picker.m_saturation, 1.0f - m_picker.m_value) * size;
            const math::Vec2 radius(k_markerRadius);

            canvas.drawRect(center - radius, radius * 2.0f, theme.popup, k_markerRadius);
            canvas.drawRect(center - radius + 1.0f, radius * 2.0f - 2.0f, theme.text, k_markerRadius);
            canvas.drawRect(center - radius + 3.0f, radius * 2.0f - 6.0f, m_picker.m_color, k_markerRadius);
        }

        void onMousePress(math::Vec2 position) override
        {
            m_dragging = true;
            onMouseMove(position);
        }

        void onMouseMove(math::Vec2 position) override
        {
            const math::Vec2 size = getSize();

            if(!m_dragging || size.x <= 0.0f || size.y <= 0.0f)
                return;

            const math::Vec2 fraction = glm::clamp(position / size, math::Vec2(0.0f), math::Vec2(1.0f));
            m_picker.changeHsv(m_picker.m_hue, fraction.x, 1.0f - fraction.y);
        }

        void onMouseRelease(bool inside) override
        {
            m_dragging = false;
            m_picker.finish();
        }

        bool acceptsFocus() const override
        {
            return true;
        }

        void onFocusGained() override
        {
            m_focused = true;
            requestRedraw();
        }

        void onFocusLost() override
        {
            m_focused = false;
            requestRedraw();
        }

        bool onKeyPress(const KeyEvent& event) override
        {
            using platform::Key;

            math::Vec2 step(0.0f);

            switch(event.key)
            {
                case Key::Left: step.x = -k_keyStep; break;
                case Key::Right: step.x = k_keyStep; break;
                case Key::Up: step.y = k_keyStep; break;
                case Key::Down: step.y = -k_keyStep; break;
                default: return false;
            }

            m_picker.changeHsv(m_picker.m_hue, m_picker.m_saturation + step.x, m_picker.m_value + step.y);
            m_picker.finish();
            return true;
        }

    private:
        ColorPicker& m_picker;
        bool m_dragging{false};
        bool m_focused{false};
    };

    class ColorPicker::HueBar : public Widget
    {
    public:
        explicit HueBar(ColorPicker& picker) : m_picker(picker)
        {

        }

    protected:
        math::Vec2 measure() const override
        {
            return {k_hueWidth, k_squareSize.y};
        }

        void onDraw(Canvas& canvas) override
        {
            const Theme& theme = getTheme();
            const math::Vec2 size = getSize();
            const auto getTop = [&](int sector) { return std::round(size.y * static_cast<float>(sector) / k_hueSectors); };
            const auto getColor = [](int sector) { return toColor(static_cast<float>(sector) * k_hueSector, 1.0f, 1.0f); };

            for(int i = 0; i < k_hueSectors; ++i)
                canvas.drawGradient({0.0f, getTop(i)}, {size.x, getTop(i + 1) - getTop(i)}, getColor(i), getColor(i + 1), Direction::Column);

            if(m_focused)
                canvas.drawBorder({}, size, theme.accent);

            const float center = m_picker.m_hue / k_maxHue * size.y;
            const math::Vec2 position(-2.0f, center - k_hueMarkerHeight * 0.5f);
            const math::Vec2 markerSize(size.x + 4.0f, k_hueMarkerHeight);

            canvas.drawRect(position, markerSize, theme.popup, theme.fieldRadius);
            canvas.drawRect(position + 1.0f, markerSize - 2.0f, theme.text, theme.fieldRadius);
        }

        void onMousePress(math::Vec2 position) override
        {
            m_dragging = true;
            onMouseMove(position);
        }

        void onMouseMove(math::Vec2 position) override
        {
            if(m_dragging && getSize().y > 0.0f)
                changeHue(position.y / getSize().y * k_maxHue);
        }

        void onMouseRelease(bool inside) override
        {
            m_dragging = false;
            m_picker.finish();
        }

        bool acceptsFocus() const override
        {
            return true;
        }

        void onFocusGained() override
        {
            m_focused = true;
            requestRedraw();
        }

        void onFocusLost() override
        {
            m_focused = false;
            requestRedraw();
        }

        bool onKeyPress(const KeyEvent& event) override
        {
            if(event.key != platform::Key::Up && event.key != platform::Key::Down)
                return false;

            changeHue(m_picker.m_hue + (event.key == platform::Key::Up ? -k_hueKeyStep : k_hueKeyStep));
            m_picker.finish();
            return true;
        }

    private:
        void changeHue(float hue)
        {
            m_picker.changeHsv(hue, m_picker.m_saturation, m_picker.m_value);
        }

        ColorPicker& m_picker;
        bool m_dragging{false};
        bool m_focused{false};
    };

    class ColorPicker::HexField : public TextField
    {
    public:
        explicit HexField(ColorPicker& picker) : m_picker(picker)
        {

        }

    protected:
        void onFocusLost() override
        {
            TextField::onFocusLost();
            apply();
        }

        bool onKeyPress(const KeyEvent& event) override
        {
            using platform::Key;

            if(event.key == Key::Enter || event.key == Key::NumpadEnter)
            {
                if(!event.repeated)
                {
                    apply();
                    selectAll();
                }

                return true;
            }

            if(event.key == Key::Escape && getText() != toHex(m_picker.m_color))
            {
                m_picker.showColor();
                selectAll();
                return true;
            }

            return TextField::onKeyPress(event);
        }

    private:
        void apply()
        {
            std::optional<Color> color = parseHex(getText());

            if(!color)
            {
                m_picker.showColor();
                return;
            }

            color->a = m_picker.m_color.a;
            m_picker.change(*color);
            m_picker.finish();
        }

        ColorPicker& m_picker;
    };

    ColorPicker::ColorPicker(Color color) : m_color(color)
    {
        updateHsv();
    }

    void ColorPicker::setColor(Color color)
    {
        if(color == m_color)
            return;

        m_color = color;
        updateHsv();
        showColor();
    }

    Color ColorPicker::getColor() const
    {
        return m_color;
    }

    bool ColorPicker::isOpen() const
    {
        return m_popup && m_popup->isOpen();
    }

    math::Vec2 ColorPicker::measure() const
    {
        return {120.0f, 32.0f};
    }

    void ColorPicker::onDraw(Canvas& canvas)
    {
        const Theme& theme = getTheme();
        const math::Vec2 size = getSize();
        const math::Vec2 sample(k_padding, std::floor((size.y - k_sampleSize) * 0.5f));

        Color border = theme.border;

        if(m_focused || isOpen())
            border = theme.accent;
        else if(m_hovered)
            border = theme.borderHovered;

        Color color = m_color;
        color.a = 255;

        canvas.drawRect({}, size, m_hovered || isOpen() ? theme.frameHovered : theme.frame, theme.fieldRadius);
        canvas.drawBorder({}, size, border, 1.0f, theme.fieldRadius);
        canvas.drawRect(sample, math::Vec2(k_sampleSize), color, theme.fieldRadius);
        canvas.drawBorder(sample, math::Vec2(k_sampleSize), theme.borderHovered, 1.0f, theme.fieldRadius);

        if(const Font* font = getFont())
        {
            const float left = k_padding + k_sampleSize + k_sampleGap;

            canvas.pushClip({left, 0.0f}, {std::max(size.x - left - k_padding, 0.0f), size.y});
            canvas.drawText(*font, {left, (size.y - font->getLineHeight()) * 0.5f}, toHex(m_color), isEnabled() ? theme.text : theme.textDim);
            canvas.popClip();
        }
    }

    void ColorPicker::onMouseEnter()
    {
        m_hovered = true;
        requestRedraw();
    }

    void ColorPicker::onMouseLeave()
    {
        m_hovered = false;
        requestRedraw();
    }

    void ColorPicker::onMousePress(math::Vec2 position)
    {
        open();
    }

    bool ColorPicker::acceptsFocus() const
    {
        return true;
    }

    void ColorPicker::onFocusGained()
    {
        m_focused = true;
        requestRedraw();
    }

    void ColorPicker::onFocusLost()
    {
        m_focused = false;
        requestRedraw();
    }

    bool ColorPicker::onKeyPress(const KeyEvent& event)
    {
        using platform::Key;

        if(event.key != Key::Space && event.key != Key::Enter && event.key != Key::NumpadEnter)
            return false;

        if(!event.repeated)
            open();

        return true;
    }

    void ColorPicker::open()
    {
        if(!m_popup)
            createPopup();

        showColor();
        m_popup->openBelow();
    }

    void ColorPicker::createPopup()
    {
        m_popup = &add<Popup>();
        m_popup->onClosed = [this] { requestFocus(); };

        Widget& content = m_popup->getContent();
        content.setLayout({Direction::Column, k_popupGap, math::Vec2(k_popupGap)});

        Widget& top = content.add<Widget>();
        top.setLayout({Direction::Row, k_popupGap});
        top.add<Square>(*this).setStretch(1.0f);
        top.add<HueBar>(*this);

        Widget& channels = content.add<Widget>();
        channels.setLayout({Direction::Row, k_labelGap, {}, Align::Center});

        constexpr std::array<const char*, 3> k_names{"R", "G", "B"};
        constexpr std::array<uint8_t Color::*, 3> k_members{&Color::r, &Color::g, &Color::b};

        for(size_t i = 0; i < m_channels.size(); ++i)
        {
            channels.add<Label>(k_names[i]).setStyle(TextStyle::Dim);

            NumberField& field = channels.add<NumberField>();
            field.setRange(0.0f, k_channelMax);
            field.setSpeed(1.0f);
            field.setDecimals(0);
            field.setSize({k_fieldWidth, 0.0f});
            field.setStretch(1.0f);
            field.onFinished = [this](float) { finish(); };
            field.onChanged = [this, member = k_members[i]](float value)
            {
                Color color = m_color;
                color.*member = static_cast<uint8_t>(std::lround(value));
                change(color);
            };

            m_channels[i] = &field;
        }

        Widget& hex = content.add<Widget>();
        hex.setLayout({Direction::Row, k_labelGap, {}, Align::Center});

        Label& label = hex.add<Label>("Hex");
        label.setStyle(TextStyle::Dim);
        label.setSize({k_hexLabelWidth, 0.0f});

        m_hex = &hex.add<HexField>(*this);
        m_hex->setSize({k_fieldWidth, 0.0f});
        m_hex->setStretch(1.0f);
    }

    void ColorPicker::showColor()
    {
        requestRedraw();

        if(!m_popup)
            return;

        m_channels[0]->setValue(m_color.r);
        m_channels[1]->setValue(m_color.g);
        m_channels[2]->setValue(m_color.b);
        m_hex->setText(toHex(m_color));
    }

    void ColorPicker::updateHsv()
    {
        const float red = m_color.r / k_channelMax;
        const float green = m_color.g / k_channelMax;
        const float blue = m_color.b / k_channelMax;
        const float max = std::max({red, green, blue});
        const float range = max - std::min({red, green, blue});

        m_value = max;

        if(max <= 0.0f)
            return;

        m_saturation = range / max;

        if(range <= 0.0f)
            return;

        if(max == red)
            m_hue = (green - blue) / range;
        else if(max == green)
            m_hue = (blue - red) / range + 2.0f;
        else
            m_hue = (red - green) / range + 4.0f;

        m_hue *= k_hueSector;

        if(m_hue < 0.0f)
            m_hue += k_maxHue;
    }

    void ColorPicker::change(Color color)
    {
        if(color == m_color)
        {
            showColor();
            return;
        }

        setColor(color);
        m_changed = true;

        if(onChanged)
            onChanged(m_color);
    }

    void ColorPicker::changeHsv(float hue, float saturation, float value)
    {
        hue = std::clamp(hue, 0.0f, k_maxHue);
        saturation = std::clamp(saturation, 0.0f, 1.0f);
        value = std::clamp(value, 0.0f, 1.0f);

        Color color = toColor(hue, saturation, value);
        color.a = m_color.a;

        const bool changed = color != m_color;

        m_hue = hue;
        m_saturation = saturation;
        m_value = value;
        m_color = color;
        showColor();

        if(!changed)
            return;

        m_changed = true;

        if(onChanged)
            onChanged(m_color);
    }

    void ColorPicker::finish()
    {
        if(!m_changed)
            return;

        m_changed = false;

        if(onFinished)
            onFinished(m_color);
    }
} //namespace vlx::ui
