#include "bridge_tools.hpp"

#include "editor_link.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/net/ip_address.hpp"
#include "vellumix/net/tcp_listener.hpp"
#include "vellumix/net/tcp_socket.hpp"
#include "vellumix/remote/protocol.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace vlx::bridge
{
    namespace
    {
        constexpr std::chrono::seconds k_closeTimeout{5};
        constexpr std::chrono::seconds k_startTimeout{60};
        constexpr std::chrono::milliseconds k_connectTimeout{50};
        constexpr std::chrono::milliseconds k_closeCheckInterval{20};
        constexpr int64_t k_lowestPort = 1024;
        constexpr int64_t k_highestPort = 65535;
        constexpr size_t k_logTailSize = 4096;
        constexpr size_t k_maxErrorLines = 30;

        constexpr std::array<std::string_view, 3> k_configurations{"Debug", "Release", "RelWithDebInfo"};

        constexpr std::string_view k_launchTool = "editor_launch";
        constexpr std::string_view k_stopTool = "editor_stop";
        constexpr std::string_view k_rebuildTool = "editor_rebuild";
        constexpr std::string_view k_connectionTool = "editor_connection";

        constexpr std::string_view k_tools = R"([
            {
                "name": "editor_launch",
                "description": "Start an editor of your own and wait until it answers. It gets its own port, so it runs beside the user's editor and those of other sessions, and all other tools reach it from then on until editor_stop. One per session. A hidden editor is closed when this session ends.",
                "inputSchema": {
                    "type": "object",
                    "properties": {
                        "configuration": {"type": "string", "enum": ["Debug", "Release", "RelWithDebInfo"], "description": "Build of the project to start, default the last one used, at first Debug. Debug has Vulkan validation, use Release for timings"},
                        "executable": {"type": "string", "description": "Absolute path of another editor to start instead, for example an older build to compare with. Its file name must start with vellumix_editor. An editor loads its shaders from the build folder it was built in, so a copy of only the .exe runs with that folder's current shaders"},
                        "visible": {"type": "boolean", "description": "Show the editor window. Default false, the editor runs hidden and captures still work. Only use true when the user asks to see it"},
                        "model": {"type": "string", "description": "Absolute path of a model file to load after the start"},
                        "port": {"type": "integer", "minimum": 1024, "maximum": 65535, "description": "Default a free one"},
                        "working_directory": {"type": "string", "description": "Absolute path, created if missing. Default an own folder in the temp folder, for a visible editor the project folder. The panel layout is not kept there: a visible editor uses the user's saved layout, a hidden one always the default layout"}
                    }
                }
            },
            {
                "name": "editor_stop",
                "description": "Close the editor that editor_launch or editor_rebuild started. The other tools reach the user's editor again afterwards, if one is open. Never closes an editor the user started.",
                "inputSchema": {"type": "object", "properties": {}}
            },
            {
                "name": "editor_rebuild",
                "description": "Close this session's own editor if it runs, build the project's editor with CMake and start it like editor_launch. Returns the compiler errors if the build fails; no editor runs then. Refuses while the user has an editor open. Unsaved scene changes are lost.",
                "inputSchema": {
                    "type": "object",
                    "properties": {
                        "configuration": {"type": "string", "enum": ["Debug", "Release", "RelWithDebInfo"], "description": "Default the last one used, at first Debug"},
                        "visible": {"type": "boolean", "description": "Show the editor window. Default false, the editor runs hidden and captures still work. Only use true when the user asks to see it"},
                        "model": {"type": "string", "description": "Absolute path of a model file to load after the start"}
                    }
                }
            },
            {
                "name": "editor_connection",
                "description": "Which editor the tools reach: port, whether this session started it, its process id, file and the end of its log.",
                "inputSchema": {"type": "object", "properties": {}}
            }
        ])";

        std::filesystem::path getBuildLogPath()
        {
            return core::fromUtf8(VLX_BRIDGE_BUILD_DIR) / "bridge" / "build.log";
        }

        std::filesystem::path getEditorPath(std::string_view configuration)
        {
            std::filesystem::path path = core::fromUtf8(VLX_BRIDGE_BUILD_DIR) / "editor";

            if(VLX_BRIDGE_MULTI_CONFIG)
                path /= core::fromUtf8(configuration);

            return path / core::fromUtf8(VLX_BRIDGE_EDITOR_FILE);
        }

        std::string readFile(const std::filesystem::path& path)
        {
            std::ifstream file(path, std::ios::binary);
            return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        }

        std::string readLogTail(const std::filesystem::path& path)
        {
            const std::string log = readFile(path);

            if(log.size() <= k_logTailSize)
                return log;

            const size_t lineStart = log.find('\n', log.size() - k_logTailSize);
            return log.substr(lineStart != std::string::npos ? lineStart + 1 : log.size() - k_logTailSize);
        }

        std::string readBuildErrors(const std::filesystem::path& path)
        {
            const std::string log = readFile(path);
            std::vector<std::string> errors;

            for(size_t start = 0; start < log.size() && errors.size() < k_maxErrorLines;)
            {
                const size_t end = std::min(log.find('\n', start), log.size());
                std::string line = log.substr(start, end - start);
                start = end + 1;

                line.erase(0, std::min(line.find_first_not_of(" \t"), line.size()));

                if(!line.empty() && line.back() == '\r')
                    line.pop_back();

                const bool isError = line.find("error ") != std::string::npos || line.find("error:") != std::string::npos || line.find("CMake Error") != std::string::npos;

                if(isError && std::find(errors.begin(), errors.end(), line) == errors.end())
                    errors.push_back(std::move(line));
            }

            if(errors.empty())
                return readLogTail(path);

            std::string result;

            for(const std::string& error : errors)
                result += error + '\n';

            return result;
        }
    } //namespace

    nlohmann::json makeTextResult(const std::string& text, bool isError)
    {
        return
        {
            {"content", nlohmann::json::array({{{"type", "text"}, {"text", text}}})},
            {"isError", isError}
        };
    }

    BridgeTools::BridgeTools(EditorLink& link) : m_link(link), m_defaultPort(link.getPort())
    {

    }

    nlohmann::json BridgeTools::list() const
    {
        return nlohmann::json::parse(k_tools);
    }

    bool BridgeTools::contains(std::string_view name) const
    {
        return name == k_launchTool || name == k_stopTool || name == k_rebuildTool || name == k_connectionTool;
    }

    void BridgeTools::call(std::string_view name, const nlohmann::json& arguments, ResultHandler onResult)
    {
        if(name == k_connectionTool)
        {
            onResult(makeTextResult(describeConnection(), false));
            return;
        }

        if(m_job)
        {
            onResult(makeTextResult("The editor is still being started, stopped or built, try again later", true));
            return;
        }

        if(name == k_launchTool)
            launch(arguments, std::move(onResult));
        else if(name == k_stopTool)
            stop(std::move(onResult));
        else
            rebuild(arguments, std::move(onResult));
    }

    void BridgeTools::poll()
    {
        if(!m_job)
            return;

        switch(m_job->step)
        {
            case Step::Stopping: updateStopping(); break;
            case Step::Building: updateBuilding(); break;
            case Step::Starting: updateStarting(); break;
            case Step::LoadingModel: break;
        }
    }

    bool BridgeTools::isBusy() const
    {
        return m_job.has_value();
    }

    void BridgeTools::closeHiddenEditor()
    {
        if(!isEditorRunning() || m_editorVisible)
            return;

        m_editor->requestClose();

        const Clock::time_point start = Clock::now();

        while(m_editor->isRunning() && Clock::now() - start < k_closeTimeout)
            std::this_thread::sleep_for(k_closeCheckInterval);

        if(m_editor->isRunning())
            m_editor->terminate();
    }

    std::filesystem::path BridgeTools::readPath(const nlohmann::json& arguments, const char* name)
    {
        std::filesystem::path path = core::fromUtf8(arguments.value(name, std::string()));

        if(!path.empty() && !path.is_absolute())
            throw std::invalid_argument(std::format("{} must be an absolute path", name));

        return path;
    }

    std::filesystem::path BridgeTools::readExecutable(const nlohmann::json& arguments)
    {
        std::filesystem::path path = readPath(arguments, "executable");

        if(path.empty())
            return path;

        if(arguments.contains("configuration"))
            throw std::invalid_argument("Pass either executable or configuration, not both");

        const std::filesystem::path editor = core::fromUtf8(VLX_BRIDGE_EDITOR_FILE);
        const std::string name = core::toUtf8(editor.stem());

        if(!core::toUtf8(path.filename()).starts_with(name) || path.extension() != editor.extension())
            throw std::invalid_argument(std::format("{} is not an editor, its file name must be {}*{}", core::toUtf8(path), name, core::toUtf8(editor.extension())));

        return path;
    }

    uint16_t BridgeTools::readPort(const nlohmann::json& arguments) const
    {
        if(!arguments.contains("port"))
            return 0;

        const int64_t port = arguments.at("port").get<int64_t>();

        if(port < k_lowestPort || port > k_highestPort)
            throw std::invalid_argument(std::format("port must be between {} and {}", k_lowestPort, k_highestPort));

        if(port == m_defaultPort)
            throw std::invalid_argument(std::format("Port {} is kept for the editor the user opens", port));

        return static_cast<uint16_t>(port);
    }

    BridgeTools::Job BridgeTools::makeLaunchJob(const nlohmann::json& arguments, ResultHandler onResult) const
    {
        Job job;
        job.configuration = arguments.value("configuration", m_configuration);
        job.model = arguments.value("model", std::string());
        job.visible = arguments.value("visible", false);
        job.onResult = std::move(onResult);

        if(std::find(k_configurations.begin(), k_configurations.end(), job.configuration) == k_configurations.end())
            throw std::invalid_argument(std::format("Unknown configuration \"{}\"", job.configuration));

        return job;
    }

    void BridgeTools::launch(const nlohmann::json& arguments, ResultHandler onResult)
    {
        if(isEditorRunning())
        {
            onResult(makeTextResult(std::format("This session already runs an editor, process {} on port {}. Close it with editor_stop first", m_editor->getId(), m_link.getPort()), true));
            return;
        }

        Job job = makeLaunchJob(arguments, std::move(onResult));
        job.executable = readExecutable(arguments);
        job.workingDirectory = readPath(arguments, "working_directory");
        job.port = readPort(arguments);

        m_job = std::move(job);

        startEditor();
    }

    void BridgeTools::stop(ResultHandler onResult)
    {
        if(!isEditorRunning())
        {
            if(m_link.getPort() == m_defaultPort)
            {
                onResult(makeTextResult(m_link.isConnected() ? "The connected editor was not started by this session, so it stays open" : "No editor was started by this session", true));
                return;
            }

            returnToDefaultPort();
            onResult(makeTextResult(std::format("The editor of this session was not running anymore. The tools reach port {} again", m_defaultPort), false));
            return;
        }

        m_job = Job{};
        m_job->onResult = std::move(onResult);
        m_editor->requestClose();
        enter(Step::Stopping);
    }

    void BridgeTools::rebuild(const nlohmann::json& arguments, ResultHandler onResult)
    {
        if(isDefaultPortInUse())
        {
            onResult(makeTextResult(std::format("The editor on port {} was not started by this session. Ask the user to close it first", m_defaultPort), true));
            return;
        }

        m_job = makeLaunchJob(arguments, std::move(onResult));
        m_job->build = true;

        if(!isEditorRunning())
        {
            startBuild();
            return;
        }

        m_editor->requestClose();
        enter(Step::Stopping);
    }

    std::string BridgeTools::describeConnection() const
    {
        std::string text = m_link.isConnected() ? std::format("Connected on port {}", m_link.getPort()) : std::format("No editor answers on port {}", m_link.getPort());

        if(!m_editor)
        {
            if(m_link.isConnected())
                text += "\nStarted by the user, its log is not available";
            else if(m_link.getPort() != m_defaultPort)
                text += std::format("\nThe editor of this session is closed. editor_launch starts a new one, editor_stop goes back to port {}", m_defaultPort);

            return text;
        }

        if(m_editor->isRunning())
            text += std::format("\nStarted by this session, process {}, {}", m_editor->getId(), core::toUtf8(m_editorFile));
        else
            text += std::format("\nThe editor of this session has exited with code {}, {}\neditor_launch starts a new one, editor_stop goes back to port {}", m_editor->getExitCode(), core::toUtf8(m_editorFile), m_defaultPort);

        return text + std::format("\n\nEnd of its log, {}:\n", core::toUtf8(m_editorLog)) + readLogTail(m_editorLog);
    }

    bool BridgeTools::isEditorRunning() const
    {
        return m_editor && m_editor->isRunning();
    }

    bool BridgeTools::isDefaultPortInUse() const
    {
        return net::TcpSocket::connect(net::IpAddress::localhost(), m_defaultPort, k_connectTimeout) != nullptr;
    }

    void BridgeTools::returnToDefaultPort()
    {
        m_editor.reset();
        m_link.setPort(m_defaultPort);
    }

    void BridgeTools::enter(Step step)
    {
        m_job->step = step;
        m_job->stepStart = Clock::now();
    }

    void BridgeTools::updateStopping()
    {
        if(!m_editor->isRunning())
        {
            afterStopped();
            return;
        }

        if(Clock::now() - m_job->stepStart > k_closeTimeout)
        {
            m_editor->terminate();
            enter(Step::Stopping);
        }
    }

    void BridgeTools::afterStopped()
    {
        if(m_job->build)
        {
            m_editor.reset();
            m_link.disconnect();
            startBuild();
            return;
        }

        returnToDefaultPort();
        finish(std::format("The editor is closed. The tools reach port {} again", m_defaultPort), false);
    }

    void BridgeTools::startBuild()
    {
        platform::ChildProcessDesc desc;
        desc.executable = core::fromUtf8(VLX_BRIDGE_CMAKE);
        desc.arguments = {"--build", VLX_BRIDGE_BUILD_DIR, "--target", "vellumix_editor", "--config", m_job->configuration};
        desc.workingDirectory = core::fromUtf8(VLX_BRIDGE_SOURCE_DIR);
        desc.logFile = getBuildLogPath();

        m_build = platform::ChildProcess::start(desc);

        if(!m_build)
        {
            finish("Failed to start CMake", true);
            return;
        }

        enter(Step::Building);
    }

    void BridgeTools::updateBuilding()
    {
        if(m_build->isRunning())
            return;

        const int exitCode = m_build->getExitCode();
        m_build.reset();

        if(exitCode != 0)
        {
            std::string errors = readBuildErrors(getBuildLogPath());

            if(errors.find("LNK1168") != std::string::npos || (errors.find("LNK1104") != std::string::npos && errors.find(VLX_BRIDGE_EDITOR_FILE) != std::string::npos))
                errors += "The editor file is in use, so an editor of this build is still running, started by the user or another session\n";

            finish("The build failed:\n" + errors, true);
            return;
        }

        startEditor();
    }

    void BridgeTools::startEditor()
    {
        const bool isProjectBuild = m_job->executable.empty();
        const std::filesystem::path executable = isProjectBuild ? getEditorPath(m_job->configuration) : m_job->executable;
        std::error_code error;

        if(!std::filesystem::exists(executable, error))
        {
            finish(isProjectBuild ? std::format("There is no {} build of the editor yet, use editor_rebuild", m_job->configuration) : std::format("Editor not found: {}", core::toUtf8(executable)), true);
            return;
        }

        uint16_t port = 0;

        if(const auto listener = net::TcpListener::create(net::IpAddress::localhost(), m_job->port))
            port = listener->getPort();

        if(port == 0)
        {
            finish(m_job->port != 0 ? std::format("Port {} is in use, leave port out to get a free one", m_job->port) : "Failed to find a free port", true);
            return;
        }

        const std::filesystem::path folder = std::filesystem::temp_directory_path(error) / "vellumix_mcp" / std::to_string(port);
        std::filesystem::path workingDirectory = m_job->workingDirectory;

        if(workingDirectory.empty())
            workingDirectory = m_job->visible ? core::fromUtf8(VLX_BRIDGE_SOURCE_DIR) : folder;

        for(const std::filesystem::path& needed : {folder, workingDirectory})
        {
            std::filesystem::create_directories(needed, error);

            if(!std::filesystem::is_directory(needed, error))
            {
                finish(std::format("Failed to create the folder {}", core::toUtf8(needed)), true);
                return;
            }
        }

        platform::ChildProcessDesc desc;
        desc.executable = executable;
        desc.arguments = {m_job->visible ? "--no-focus" : "--hidden", "--port", std::to_string(port)};
        desc.workingDirectory = workingDirectory;
        desc.logFile = folder / "editor.log";
        desc.endWithParent = !m_job->visible;

        m_editor = platform::ChildProcess::start(desc);

        if(!m_editor)
        {
            finish("Failed to start the editor", true);
            return;
        }

        if(isProjectBuild)
            m_configuration = m_job->configuration;

        m_editorFile = desc.executable;
        m_editorLog = desc.logFile;
        m_editorVisible = m_job->visible;
        m_link.setPort(port);
        enter(Step::Starting);
    }

    void BridgeTools::updateStarting()
    {
        if(!m_editor->isRunning())
        {
            finish(std::format("The editor exited with code {}. End of its log:\n{}", m_editor->getExitCode(), readLogTail(m_editorLog)), true);
            return;
        }

        if(!m_link.isConnected())
        {
            if(Clock::now() - m_job->stepStart > k_startTimeout)
                finish("The editor started but does not answer. End of its log:\n" + readLogTail(m_editorLog), true);

            return;
        }

        const std::string started = std::format("The editor is running, process {}, port {}, {}", m_editor->getId(), m_link.getPort(), core::toUtf8(m_editorFile));

        if(m_job->model.empty())
        {
            finish(started, false);
            return;
        }

        enter(Step::LoadingModel);

        const nlohmann::json parameters = {{"name", "load_model"}, {"arguments", {{"path", m_job->model}}}};

        m_link.call(remote::k_callTool, parameters, [this, started](const nlohmann::json& result, const std::string& error)
        {
            if(!error.empty())
            {
                finish(started + "\nLoading the model failed: " + error, true);
                return;
            }

            nlohmann::json combined = result;
            const nlohmann::json startedText = {{"type", "text"}, {"text", started}};
            combined["content"].insert(combined["content"].begin(), startedText);

            const ResultHandler onResult = std::move(m_job->onResult);
            m_job.reset();
            onResult(combined);
        });
    }

    void BridgeTools::finish(const std::string& text, bool isError)
    {
        const ResultHandler onResult = std::move(m_job->onResult);
        m_job.reset();
        onResult(makeTextResult(text, isError));
    }
} //namespace vlx::bridge
