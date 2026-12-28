#ifndef VLX_PLATFORM_PRIVATE_PATHS_HPP
#define VLX_PLATFORM_PRIVATE_PATHS_HPP

#include "text_buffer.hpp"

#include <cstddef>
#include <string_view>

namespace vlx::platform
{
    class PrivatePaths
    {
    public:
        static constexpr std::string_view k_replacement = "~";

        void setHome(std::string_view home);

        template<typename Text>
        void appendHidden(Text& out, std::string_view text) const
        {
            size_t copied = 0;

            for(size_t i = 0; i < text.size(); ++i)
            {
                const size_t length = matchHome(text, i);

                if(length == 0)
                    continue;

                out.append(text.substr(copied, i - copied));
                out.append(k_replacement);

                copied = i + length;
                i = copied - 1;
            }

            out.append(text.substr(copied));
        }

    private:
        size_t matchHome(std::string_view text, size_t start) const;

        FixedText<512> m_home;
    };

    size_t matchPath(std::string_view text, size_t start, std::string_view path);
} //namespace vlx::platform

#endif //VLX_PLATFORM_PRIVATE_PATHS_HPP
