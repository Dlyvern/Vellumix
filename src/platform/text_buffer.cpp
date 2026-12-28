#include "text_buffer.hpp"

#include <charconv>

namespace vlx::platform
{
    std::string_view cutText(std::string_view text, size_t maxBytes)
    {
        if(text.size() <= maxBytes)
            return text;

        while(maxBytes > 0 && (static_cast<unsigned char>(text[maxBytes]) & 0xC0) == 0x80)
            --maxBytes;

        return text.substr(0, maxBytes);
    }

    TextBuffer::TextBuffer(std::span<char> storage) : m_storage(storage)
    {

    }

    TextBuffer& TextBuffer::append(std::string_view text)
    {
        text = cutText(text, m_storage.size() - m_size);
        std::copy(text.begin(), text.end(), m_storage.begin() + static_cast<std::ptrdiff_t>(m_size));

        if(const size_t newLine = text.rfind('\n'); newLine != std::string_view::npos)
            m_lineStart = m_size + newLine + 1;

        m_size += text.size();
        return *this;
    }

    TextBuffer& TextBuffer::appendNumber(uint64_t value, size_t minDigits)
    {
        std::array<char, 20> digits;
        const size_t size = static_cast<size_t>(std::to_chars(digits.data(), digits.data() + digits.size(), value).ptr - digits.data());

        for(size_t i = size; i < minDigits; ++i)
            append("0");

        return append({digits.data(), size});
    }

    TextBuffer& TextBuffer::appendHex(uint64_t value)
    {
        std::array<char, 16> digits;
        const char* const end = std::to_chars(digits.data(), digits.data() + digits.size(), value, 16).ptr;

        return append("0x").append({digits.data(), static_cast<size_t>(end - digits.data())});
    }

    TextBuffer& TextBuffer::padTo(size_t column)
    {
        while(m_size - m_lineStart < column && m_size < m_storage.size())
            append(" ");

        return *this;
    }

    void TextBuffer::clear()
    {
        m_size = 0;
        m_lineStart = 0;
    }

    std::string_view TextBuffer::getText() const
    {
        return {m_storage.data(), m_size};
    }
} //namespace vlx::platform
