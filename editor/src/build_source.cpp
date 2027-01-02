#include "build_source.hpp"

#include <algorithm>
#include <format>
#include <iterator>
#include <regex>
#include <sstream>
#include <utility>

namespace vlx::editor
{
    static std::string hideComments(std::string code)
    {
        bool isQuoted = false;
        bool isComment = false;

        for(char& letter : code)
        {
            if(letter == '\n')
                isComment = false;
            else if(letter == '"' && !isComment)
                isQuoted = !isQuoted;
            else if(letter == '#' && !isQuoted)
                isComment = true;

            if(isComment && letter != '\r')
                letter = ' ';
        }

        return code;
    }

    BuildSource::BuildSource(std::string text)
        : m_text(std::move(text)), m_code(hideComments(m_text)), m_newLine(m_text.find("\r\n") == std::string::npos ? "\n" : "\r\n")
    {

    }

    bool BuildSource::addScript(const std::string& script, std::vector<std::string> allScripts)
    {
        static const std::regex s_call(R"(\bvlx_add_game_library\s*\(([^)]*)\))");

        if(findsScripts())
            return true;

        const std::sregex_iterator call(m_code.begin(), m_code.end(), s_call);
        const std::sregex_iterator end;

        if(call == end || std::next(call) != end)
            return false;

        std::istringstream words(call->str(1));
        std::string library;
        words >> library;

        std::vector<std::string> listed{std::istream_iterator<std::string>(words), std::istream_iterator<std::string>()};
        listed.push_back(script);

        std::ranges::sort(listed);
        std::ranges::sort(allScripts);

        const size_t position = static_cast<size_t>(call->position());
        const size_t length = static_cast<size_t>(call->length());
        const size_t lineStart = m_text.rfind('\n', position) + 1;
        const std::string indent = m_text.substr(lineStart, position - lineStart);

        const bool hasComment = m_text.compare(position, length, m_code, position, length) != 0;
        const bool startsLine = indent.find_first_not_of(" \t") == std::string::npos;
        const bool isNameFree = m_code.find("sources") == std::string::npos;

        if(listed != allScripts || hasComment || !startsLine || !isNameFree)
            return false;

        m_text.replace(position, length, std::format("file(GLOB_RECURSE sources CONFIGURE_DEPENDS scripts/*.cpp){}{}vlx_add_game_library({} ${{sources}})", m_newLine, indent, library));
        m_code = hideComments(m_text);
        return true;
    }

    const std::string& BuildSource::getText() const
    {
        return m_text;
    }

    bool BuildSource::findsScripts() const
    {
        static const std::regex s_search(R"(\bfile\s*\(\s*GLOB(_RECURSE)?\s[^)]*\bCONFIGURE_DEPENDS\b[^)]*\bscripts/\*\.cpp\b)", std::regex::icase);
        return std::regex_search(m_code, s_search);
    }
} //namespace vlx::editor
