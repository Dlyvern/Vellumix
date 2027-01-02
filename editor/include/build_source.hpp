#ifndef VLX_EDITOR_BUILD_SOURCE_HPP
#define VLX_EDITOR_BUILD_SOURCE_HPP

#include <string>
#include <vector>

namespace vlx::editor
{
    class BuildSource
    {
    public:
        explicit BuildSource(std::string text);

        bool addScript(const std::string& script, std::vector<std::string> allScripts);

        const std::string& getText() const;

    private:
        bool findsScripts() const;

        std::string m_text;
        std::string m_code;
        std::string m_newLine;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_BUILD_SOURCE_HPP
