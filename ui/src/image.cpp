#include "vellumix/ui/image.hpp"

#include "utf8.hpp"

#include "vellumix/ui/canvas.hpp"
#include "vellumix/ui/font.hpp"

#include <array>
#include <cstdint>
#include <string_view>
#include <utility>

namespace vlx::ui
{
    namespace
    {
        constexpr std::array<uint32_t, 6> k_placeholderColors{0x4f6272, 0x655a78, 0x785a62, 0x78694c, 0x54705a, 0x4a6d70};

        Color getPlaceholderColor(std::string_view text)
        {
            uint32_t hash = 2166136261u;

            for(const char character : text)
                hash = (hash ^ static_cast<uint8_t>(character)) * 16777619u;

            return Color::fromHex(k_placeholderColors[hash % k_placeholderColors.size()]);
        }
    } //namespace

    void Image::setBitmap(std::shared_ptr<const Bitmap> bitmap)
    {
        if(bitmap == m_bitmap)
            return;

        m_bitmap = std::move(bitmap);
        requestRedraw();
    }

    void Image::setPlaceholder(std::string text)
    {
        if(text == m_placeholder)
            return;

        m_placeholder = std::move(text);
        requestRedraw();
    }

    void Image::setRadius(float radius)
    {
        if(radius == m_radius)
            return;

        m_radius = radius;
        requestRedraw();
    }

    const Bitmap* Image::getBitmap() const
    {
        return m_bitmap.get();
    }

    const std::string& Image::getPlaceholder() const
    {
        return m_placeholder;
    }

    std::string Image::getPlaceholderLetter() const
    {
        std::string letter;

        if(m_placeholder.empty())
            return letter;

        std::string_view rest = m_placeholder;
        char32_t character = takeCharacter(rest);

        if(character >= U'a' && character <= U'z')
            character -= U'a' - U'A';

        appendCharacter(letter, character);
        return letter;
    }

    float Image::getRadius() const
    {
        return m_radius.value_or(getTheme().radius);
    }

    void Image::onDraw(Canvas& canvas)
    {
        if(m_bitmap)
            canvas.drawBitmapCropped(*m_bitmap, {}, getSize(), getRadius());
        else
            drawPlaceholder(canvas);
    }

    void Image::drawPlaceholder(Canvas& canvas) const
    {
        canvas.drawRect({}, getSize(), getPlaceholderColor(m_placeholder), getRadius());

        const Font* font = getFont();

        if(!font || m_placeholder.empty() || getSize().x <= 0.0f || getSize().y <= 0.0f)
            return;

        const std::string letter = getPlaceholderLetter();
        canvas.drawText(*font, (getSize() - font->measure(letter)) * 0.5f, letter, getTheme().text);
    }
} //namespace vlx::ui
