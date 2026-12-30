#ifndef VLX_EDITOR_GAME_SOURCE_HPP
#define VLX_EDITOR_GAME_SOURCE_HPP

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    class GameSource
    {
    public:
        explicit GameSource(std::string text);

        static std::string makeInclude(std::string_view header);
        static std::string makeCall(std::string_view script, std::string_view game = "game");

        bool hasScript(std::string_view script) const;
        bool addScript(std::string_view script, std::string_view header);

        const std::string& getText() const;

    private:
        struct Line
        {
            size_t start{0};
            size_t end{0};
        };

        struct Insertion
        {
            size_t position{0};
            std::string text;
        };

        std::vector<Line> findLines() const;
        std::optional<Insertion> findIncludePlace(std::string_view header) const;
        std::optional<Insertion> findCallPlace(std::string_view script) const;

        std::string m_text;
        std::string m_code;
        std::string m_newLine;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_GAME_SOURCE_HPP
