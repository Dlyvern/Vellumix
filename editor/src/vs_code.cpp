#include "vs_code.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "vellumix/platform/child_process.hpp"

#include <nlohmann/json.hpp>

#include <fstream>
#include <iterator>
#include <string_view>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    VsCode::VsCode(std::filesystem::path program, std::filesystem::path sdk) : m_program(std::move(program)), m_sdk(std::move(sdk))
    {

    }

    bool VsCode::isInstalled() const
    {
        return !m_program.empty();
    }

    void VsCode::setUp(const std::filesystem::path& project) const
    {
        constexpr const char* k_headersFile = "c_cpp_properties.json";

        const std::filesystem::path folder = project / ".vscode";
        std::error_code error;
        std::filesystem::create_directories(folder, error);

        for(const char* name : {"settings.json", k_headersFile})
        {
            if(!std::filesystem::exists(folder / name, error))
                std::filesystem::copy_file(m_sdk / "vscode" / name, folder / name, error);

            if(error)
                VLX_WARN("{} could not be written, error {}", core::toUtf8(folder / name), error.value());
        }

        setHeaders(folder / k_headersFile);
    }

    void VsCode::setHeaders(const std::filesystem::path& file) const
    {
        constexpr std::string_view k_name = "\"Vellumix\"";
        constexpr std::string_view k_end = "/sdk/include\"";

        std::ifstream stream(file, std::ios::binary);
        std::string text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
        stream.close();

        const size_t name = text.find(k_name);
        const size_t end = name != std::string::npos ? text.find(k_end, name) : std::string::npos;

        if(end == std::string::npos)
            return;

        const size_t start = text.rfind('"', end);
        const std::u8string headers = (m_sdk / "include").generic_u8string();
        const std::string wanted = nlohmann::json(std::string(headers.begin(), headers.end())).dump();

        if(text.substr(start, end + k_end.size() - start) == wanted)
            return;

        text.replace(start, end + k_end.size() - start, wanted);
        std::ofstream(file, std::ios::binary) << text;
    }

    bool VsCode::open(const std::filesystem::path& project, const std::filesystem::path& file, uint32_t line) const
    {
        if(!isInstalled())
            return false;

        setUp(project);

        platform::ChildProcessDesc desc;
        desc.executable = m_program;
        desc.arguments = makeArguments(project, file, line);
        desc.workingDirectory = m_program.parent_path();

        return platform::ChildProcess::start(desc) != nullptr;
    }

    std::vector<std::string> VsCode::makeArguments(std::filesystem::path project, std::filesystem::path file, uint32_t line)
    {
        std::vector<std::string> arguments{core::toUtf8(project.make_preferred())};

        if(!file.empty())
        {
            const std::string place = core::toUtf8(file.make_preferred());
            arguments.insert(arguments.end(), {"--goto", line > 0 ? place + ":" + std::to_string(line) : place});
        }

        return arguments;
    }
} //namespace vlx::editor
