#include "game_source.hpp"

#include <algorithm>
#include <format>
#include <regex>
#include <utility>

namespace vlx::editor
{
    static std::string hideComments(std::string code)
    {
        size_t i = 0;

        while(i < code.size())
        {
            const char letter = code[i];
            const std::string_view rest = std::string_view(code).substr(i);

            if(letter == '"' || letter == '\'')
            {
                for(++i; i < code.size() && code[i] != letter && code[i] != '\n'; ++i)
                    if(code[i] == '\\')
                        ++i;

                ++i;
            }
            else if(rest.starts_with("//") || rest.starts_with("/*"))
            {
                const bool isLine = rest.starts_with("//");
                const size_t length = isLine ? rest.find('\n') : rest.find("*/", 2);
                const size_t end = length == std::string_view::npos ? code.size() : i + length + (isLine ? 0 : 2);

                for(; i < end; ++i)
                    if(code[i] != '\n' && code[i] != '\r')
                        code[i] = ' ';
            }
            else
            {
                ++i;
            }
        }

        return code;
    }

    GameSource::GameSource(std::string text)
        : m_text(std::move(text)), m_code(hideComments(m_text)), m_newLine(m_text.find("\r\n") == std::string::npos ? "\n" : "\r\n")
    {

    }

    std::string GameSource::makeInclude(std::string_view header)
    {
        return std::format("#include \"{}\"", header);
    }

    std::string GameSource::makeCall(std::string_view script, std::string_view game)
    {
        return std::format("{}.scripts.add<{}>(\"{}\");", game, script, script);
    }

    bool GameSource::hasScript(std::string_view script) const
    {
        return m_code.find(std::format(".scripts.add<{}>", script)) != std::string::npos;
    }

    bool GameSource::addScript(std::string_view script, std::string_view header)
    {
        const std::optional<Insertion> include = findIncludePlace(header);
        const std::optional<Insertion> call = findCallPlace(script);

        if(!include || !call || include->position > call->position)
            return false;

        m_text.insert(call->position, call->text);
        m_text.insert(include->position, include->text);
        m_code = hideComments(m_text);
        return true;
    }

    const std::string& GameSource::getText() const
    {
        return m_text;
    }

    std::vector<GameSource::Line> GameSource::findLines() const
    {
        std::vector<Line> lines;
        size_t start = 0;

        for(size_t end = m_code.find('\n'); end != std::string::npos; end = m_code.find('\n', start))
        {
            lines.push_back({start, end + 1});
            start = end + 1;
        }

        return lines;
    }

    std::optional<GameSource::Insertion> GameSource::findIncludePlace(std::string_view header) const
    {
        static const std::regex s_include(R"re(\s*#\s*include\s*"([^"]+)"\s*)re");

        const std::vector<Line> lines = findLines();
        std::smatch match;

        const auto readInclude = [&](const Line& line)
        {
            const bool found = std::regex_match(m_code.begin() + static_cast<std::ptrdiff_t>(line.start), m_code.begin() + static_cast<std::ptrdiff_t>(line.end), match, s_include);
            return found ? match[1].str() : std::string();
        };

        const auto isOwn = [](const std::string& name)
        {
            return !name.empty() && !name.starts_with("engine/") && !name.starts_with("vellumix/");
        };

        auto line = std::ranges::find_if(lines, [&](const Line& candidate) { return !readInclude(candidate).empty(); });

        if(line == lines.end())
            return std::nullopt;

        std::string text = makeInclude(header) + m_newLine;

        if(!isOwn(readInclude(*line)))
            return Insertion{line->start, text + m_newLine};

        size_t position = line->start;

        for(; line != lines.end(); ++line)
        {
            const std::string name = readInclude(*line);

            if(!isOwn(name) || name > header)
                break;

            if(name == header)
                return Insertion{line->start, {}};

            position = line->end;
        }

        return Insertion{position, std::move(text)};
    }

    std::optional<GameSource::Insertion> GameSource::findCallPlace(std::string_view script) const
    {
        static const std::regex s_call(R"(([ \t]*)(\w+)\.scripts\.add<.*;\s*)");
        static const std::regex s_function(R"(registerGame\s*\([\w\s:]*&\s*(\w+)\s*\)\s*\{[ \t\r]*\n)");

        const std::vector<Line> lines = findLines();
        std::smatch match;

        for(auto line = lines.rbegin(); line != lines.rend(); ++line)
            if(std::regex_match(m_code.begin() + static_cast<std::ptrdiff_t>(line->start), m_code.begin() + static_cast<std::ptrdiff_t>(line->end), match, s_call))
                return Insertion{line->end, match[1].str() + makeCall(script, match[2].str()) + m_newLine};

        if(!std::regex_search(m_code, match, s_function))
            return std::nullopt;

        const size_t position = static_cast<size_t>(match.position() + match.length());
        const size_t next = m_text.find_first_not_of(" \t", position);

        if(next == std::string::npos)
            return std::nullopt;

        const bool isEmpty = m_text[next] == '}' || m_text[next] == '\r' || m_text[next] == '\n';
        const std::string indent = isEmpty ? "    " : m_text.substr(position, next - position);

        return Insertion{position, indent + makeCall(script, match[1].str()) + m_newLine + (isEmpty ? "" : m_newLine)};
    }
} //namespace vlx::editor
