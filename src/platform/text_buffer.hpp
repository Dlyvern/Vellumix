#ifndef VLX_PLATFORM_TEXT_BUFFER_HPP
#define VLX_PLATFORM_TEXT_BUFFER_HPP

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace vlx::platform
{
    std::string_view cutText(std::string_view text, size_t maxBytes);

    template<size_t Capacity>
    class FixedText
    {
    public:
        void set(std::string_view text)
        {
            text = cutText(text, Capacity);
            std::copy(text.begin(), text.end(), m_data.begin());
            m_size = text.size();
        }

        std::string_view get() const
        {
            return {m_data.data(), std::min(m_size, Capacity)};
        }

        bool isEmpty() const
        {
            return m_size == 0;
        }

    private:
        std::array<char, Capacity> m_data{};
        size_t m_size{0};
    };

    class TextBuffer
    {
    public:
        explicit TextBuffer(std::span<char> storage);

        TextBuffer& append(std::string_view text);
        TextBuffer& appendNumber(uint64_t value, size_t minDigits = 1);
        TextBuffer& appendHex(uint64_t value);
        TextBuffer& padTo(size_t column);
        void clear();

        std::string_view getText() const;

    private:
        std::span<char> m_storage;
        size_t m_size{0};
        size_t m_lineStart{0};
    };
} //namespace vlx::platform

#endif //VLX_PLATFORM_TEXT_BUFFER_HPP
