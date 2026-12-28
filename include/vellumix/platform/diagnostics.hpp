#ifndef VLX_PLATFORM_DIAGNOSTICS_HPP
#define VLX_PLATFORM_DIAGNOSTICS_HPP

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace vlx::platform
{
    struct DiagnosticsDesc
    {
        std::string program;
        std::string version;
        std::filesystem::path directory;
        uint32_t keptLogs{10};
        uint32_t keptReports{10};
    };

    class Diagnostics
    {
    public:
        static std::unique_ptr<Diagnostics> start(const DiagnosticsDesc& desc);
        ~Diagnostics();
        Diagnostics(const Diagnostics&) = delete;
        Diagnostics& operator=(const Diagnostics&) = delete;

        const std::filesystem::path& getLogFile() const;

        static void setLine(std::string_view name, std::string_view value);
        static void removeLine(std::string_view name);
        static void setGraphicsCard(std::string_view name, std::string_view driver);

        [[noreturn]] static void crash(std::string_view what);

    private:
        struct Impl;
        explicit Diagnostics(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };
} //namespace vlx::platform

#endif //VLX_PLATFORM_DIAGNOSTICS_HPP
