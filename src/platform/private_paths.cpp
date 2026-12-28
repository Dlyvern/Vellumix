#include "private_paths.hpp"

namespace vlx::platform
{
    namespace
    {
        bool isSeparator(char character)
        {
            return character == '/' || character == '\\';
        }

        char toLower(char character)
        {
            return character >= 'A' && character <= 'Z' ? static_cast<char>(character - 'A' + 'a') : character;
        }

        bool isLetter(char character)
        {
            return toLower(character) >= 'a' && toLower(character) <= 'z';
        }

        bool endsName(char character)
        {
            return isSeparator(character) || std::string_view("\"'<>|*?:;,()[]\n\r\t").find(character) != std::string_view::npos;
        }
    } //namespace

    size_t matchPath(std::string_view text, size_t start, std::string_view path)
    {
        size_t position = start;

        for(size_t i = 0; i < path.size(); ++i)
        {
            if(position >= text.size())
                return 0;

            if(!isSeparator(path[i]))
            {
                if(toLower(text[position]) != toLower(path[i]))
                    return 0;

                ++position;
                continue;
            }

            if(!isSeparator(text[position]))
                return 0;

            while(position < text.size() && isSeparator(text[position]))
                ++position;

            while(i + 1 < path.size() && isSeparator(path[i + 1]))
                ++i;
        }

        return position - start;
    }

    void PrivatePaths::setHome(std::string_view home)
    {
        while(!home.empty() && isSeparator(home.back()))
            home.remove_suffix(1);

        m_home.set(home);
    }

    size_t PrivatePaths::matchHome(std::string_view text, size_t start) const
    {
        if(!m_home.isEmpty())
        {
            const size_t length = matchPath(text, start, m_home.get());
            const size_t end = start + length;

            if(length > 0 && (end == text.size() || endsName(text[end]) || text[end] == ' ' || text[end] == '.'))
                return length;
        }

        size_t folder = 0;

        if(isLetter(text[start]) && (start == 0 || !isLetter(text[start - 1])))
            folder = matchPath(text, start + 1, ":/users/") + 1;
        else if(text[start] == '/' && (start == 0 || endsName(text[start - 1]) || text[start - 1] == ' '))
            folder = matchPath(text, start, "/home/");

        if(folder <= 1)
            return 0;

        const size_t name = start + folder;
        size_t end = name;

        while(end < text.size() && !endsName(text[end]))
            ++end;

        if(end == text.size() || !isSeparator(text[end]))
            end = std::min(end, text.find(' ', name));

        return end > name ? end - start : 0;
    }
} //namespace vlx::platform
