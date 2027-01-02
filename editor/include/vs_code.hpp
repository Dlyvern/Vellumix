#ifndef VLX_EDITOR_VS_CODE_HPP
#define VLX_EDITOR_VS_CODE_HPP

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace vlx::editor
{
    class VsCode
    {
    public:
        VsCode(std::filesystem::path program, std::filesystem::path sdk);

        bool isInstalled() const;
        void setUp(const std::filesystem::path& project) const;
        bool open(const std::filesystem::path& project, const std::filesystem::path& file = {}, uint32_t line = 0) const;

        static std::vector<std::string> makeArguments(std::filesystem::path project, std::filesystem::path file, uint32_t line);

    private:
        void setHeaders(const std::filesystem::path& file) const;

        std::filesystem::path m_program;
        std::filesystem::path m_sdk;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_VS_CODE_HPP
