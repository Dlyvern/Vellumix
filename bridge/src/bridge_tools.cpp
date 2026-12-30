#include "bridge_tools.hpp"

#include "editor_link.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/net/ip_address.hpp"
#include "vellumix/net/tcp_listener.hpp"
#include "vellumix/platform/process.hpp"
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

namespace vlx::bridge
{
    namespace
    {
        constexpr std::chrono::seconds k_closeTimeout{5};
        constexpr std::chrono::seconds k_startTimeout{60};
        constexpr std::chrono::milliseconds k_closeCheckInterval{20};
        constexpr int64_t k_lowestPort = 1024;
        constexpr int64_t k_highestPort = 65535;
        constexpr size_t k_logTailSize = 4096;

        constexpr std::array<std::string_view, 3> k_configurations{"Debug", "Release", "RelWithDebInfo"};

        constexpr std::string_view k_launchTool = "editor_launch";
        constexpr std::string_view k_stopTool = "editor_stop";
        constexpr std::string_view k_connectionTool = "editor_connection";

        constexpr std::string_view k_tools = R"([
            {
                "name": "editor_launch",
                "description": "Start an editor of your own and wait until it answers. It gets its own port, so it runs beside the user's editor and those of other sessions, and all other tools reach it from then on until editor_stop. One per session. A hidden editor is closed when this session ends.",
                "inputSchema": {
                    "type": "object",
                    "properties": {
                        "project": {"type": "string", "description": "Absolute path of a .vlxproject file to open. Default no project. The next tool waits until its start scene is loaded. The editor also writes into the folder of the project, so pass a copy if you only test something"},
                        "configuration": {"type": "string", "enum": ["Debug", "Release", "RelWithDebInfo"], "description": "Build of the editor to start, default the last one used, at first Debug. Debug has Vulkan validation, use Release for timings"},
                        "executable": {"type": "string", "description": "Absolute path of another editor to start instead, for example an older build to compare with. Its file name must start with vellumix_editor. An editor loads the shaders and fonts beside it, so copy its whole folder, never only the .exe"},
                        "visible": {"type": "boolean", "description": "Show the editor window. Default false, the editor runs hidden and captures still work. Only use true when the user asks to see it"},
                        "model": {"type": "string", "description": "Absolute path of a model file to load after the start"},
                        "gpu": {"type": "string", "description": "Name of the graphics card to use, for example to test on the slower one of a laptop. editor_status lists the names under graphics_card. Default the one the editor picks itself. If there is no such card, the editor is closed again and the answer names all cards"},
                        "port": {"type": "integer", "minimum": 1024, "maximum": 65535, "description": "Default a free one"},
                        "working_directory": {"type": "string", "description": "Absolute path, created if missing. Default an own folder in the temp folder. The panel layout is not kept there: a visible editor uses the user's saved layout, a hidden one always the default layout"}
                    }
                }
            },
            {
                "name": "editor_stop",
                "description": "Close the editor that editor_launch started. The answer lists warnings and errors that came up while it closed. The other tools reach the user's editor again afterwards, if one is open. Never closes an editor the user started.",
                "inputSchema": {"type": "object", "properties": {}}
            },
            {
                "name": "editor_connection",
                "description": "Which editor the tools reach: port, whether this session started it, its process id, file and the end of its log, also after a crash. log_read is better while the editor runs.",
                "inputSchema": {"type": "object", "properties": {}}
            }
        ])";

        std::string readFile(const std::filesystem::path& path)
        {
            std::ifstream file(path, std::ios::binary);
            return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        }

        std::string getTail(const std::string& log)
        {
            if(log.size() <= k_logTailSize)
                return log;

            const size_t lineStart = log.find('\n', log.size() - k_logTailSize);
            return log.substr(lineStart != std::string::npos ? lineStart + 1 : log.size() - k_logTailSize);
        }

        std::string readLogTail(const std::filesystem::path& path)
        {
            return getTail(readFile(path));
        }

        void refuseUnknownArguments(std::string_view name, const nlohmann::json& arguments)
        {
            for(const nlohmann::json& tool : nlohmann::json::parse(k_tools))
            {
                if(tool["name"].get<std::string>() != name)
                    continue;

                for(const auto& argument : arguments.items())
                {
                    if(!tool["inputSchema"]["properties"].contains(argument.key()))
                        throw std::invalid_argument(std::format("Unknown argument \"{}\"", argument.key()));
                }
            }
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

    BridgeTools::BridgeTools(EditorLink& link, const std::filesystem::path& editorsFolder) : m_link(link), m_defaultPort(link.getPort()), m_editorsFolder(editorsFolder)
    {

    }

    nlohmann::json BridgeTools::list() const
    {
        nlohmann::json tools = nlohmann::json::parse(k_tools);

        if(m_editorsFolder.empty())
        {
            for(nlohmann::json& tool : tools)
                tool["inputSchema"]["properties"].erase("configuration");
        }

        return tools;
    }

    bool BridgeTools::contains(std::string_view name) const
    {
        return name == k_launchTool || name == k_stopTool || name == k_connectionTool;
    }

    void BridgeTools::call(std::string_view name, const nlohmann::json& arguments, ResultHandler onResult)
    {
        refuseUnknownArguments(name, arguments);

        if(name == k_connectionTool)
        {
            onResult(makeTextResult(describeConnection(), false));
            return;
        }

        if(m_job)
        {
            onResult(makeTextResult("The editor is still being started or stopped, try again later", true));
            return;
        }

        if(name == k_launchTool)
            launch(arguments, std::move(onResult));
        else
            stop(std::move(onResult));
    }

    void BridgeTools::poll()
    {
        if(!m_job)
            return;

        switch(m_job->step)
        {
            case Step::Stopping: updateStopping(); break;
            case Step::Starting: updateStarting(); break;
            case Step::CheckingGraphicsCard: break;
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

    std::filesystem::path BridgeTools::readProject(const nlohmann::json& arguments)
    {
        std::filesystem::path path = readPath(arguments, "project");
        std::error_code error;

        if(!path.empty() && !std::filesystem::is_regular_file(path, error))
            throw std::invalid_argument(std::format("There is no project file {}", core::toUtf8(path)));

        return path;
    }

    std::string BridgeTools::readConfiguration(const nlohmann::json& arguments) const
    {
        if(!arguments.contains("configuration"))
            return m_configuration;

        if(m_editorsFolder.empty())
            throw std::invalid_argument("There is only one build of the editor here, leave configuration out");

        const std::string configuration = arguments.at("configuration").get<std::string>();

        if(std::find(k_configurations.begin(), k_configurations.end(), configuration) == k_configurations.end())
            throw std::invalid_argument(std::format("Unknown configuration \"{}\"", configuration));

        return configuration;
    }

    std::filesystem::path BridgeTools::getEditorFile(const std::string& configuration) const
    {
        const std::filesystem::path folder = m_editorsFolder.empty() ? platform::getExecutableDirectory() : m_editorsFolder / configuration;
        return folder / core::fromUtf8(VLX_BRIDGE_EDITOR_FILE);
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

    void BridgeTools::launch(const nlohmann::json& arguments, ResultHandler onResult)
    {
        if(isEditorRunning())
        {
            onResult(makeTextResult(std::format("This session already runs an editor, process {} on port {}. Close it with editor_stop first", m_editor->getId(), m_link.getPort()), true));
            return;
        }

        Job job;
        job.configuration = readConfiguration(arguments);
        job.executable = readExecutable(arguments);
        job.project = readProject(arguments);
        job.workingDirectory = readPath(arguments, "working_directory");
        job.port = readPort(arguments);
        job.graphicsCard = arguments.value("gpu", std::string());
        job.model = arguments.value("model", std::string());
        job.visible = arguments.value("visible", false);
        job.onResult = std::move(onResult);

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
        closeEditor();
    }

    std::string BridgeTools::describeConnection() const
    {
        std::string text = m_link.isConnected() ? std::format("Connected on port {}", m_link.getPort()) : std::format("No editor answers on port {}", m_link.getPort());

        if(!m_editor)
        {
            if(m_link.isConnected())
                text += "\nStarted by the user, log_read shows its log";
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

    void BridgeTools::closeEditor()
    {
        m_job->logSize = readFile(m_editorLog).size();
        m_editor->requestClose();
        enter(Step::Stopping);
    }

    void BridgeTools::updateStopping()
    {
        if(!m_editor->isRunning())
        {
            const std::string log = readFile(m_editorLog);
            const std::string last = log.substr(std::min(m_job->logSize, log.size()));
            const bool hasProblems = last.find("[warn]") != std::string::npos || last.find("[error]") != std::string::npos;

            const bool hasFailed = !m_job->failure.empty();
            std::string text = hasFailed ? m_job->failure : std::format("The editor is closed. The tools reach port {} again", m_defaultPort);

            if(hasProblems)
                text += "\nIts log while it closed:\n" + getTail(last);

            returnToDefaultPort();
            finish(text, hasFailed);
            return;
        }

        if(Clock::now() - m_job->stepStart > k_closeTimeout)
        {
            m_editor->terminate();
            enter(Step::Stopping);
        }
    }

    void BridgeTools::startEditor()
    {
        const std::filesystem::path executable = m_job->executable.empty() ? getEditorFile(m_job->configuration) : m_job->executable;
        std::error_code error;

        if(!std::filesystem::exists(executable, error))
        {
            finish(std::format("There is no editor {}", core::toUtf8(executable)), true);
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
        const std::filesystem::path workingDirectory = m_job->workingDirectory.empty() ? folder : m_job->workingDirectory;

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

        if(!m_job->project.empty())
            desc.arguments.insert(desc.arguments.end(), {"--project", core::toUtf8(m_job->project)});

        if(!m_job->graphicsCard.empty())
            desc.arguments.insert(desc.arguments.end(), {"--gpu", m_job->graphicsCard});

        m_editor = platform::ChildProcess::start(desc);

        if(!m_editor)
        {
            finish("Failed to start the editor", true);
            return;
        }

        if(m_job->executable.empty())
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

        if(m_job->graphicsCard.empty())
        {
            finishStart();
            return;
        }

        enter(Step::CheckingGraphicsCard);

        const nlohmann::json parameters = {{"name", "editor_status"}, {"arguments", nlohmann::json::object()}};
        m_link.call(remote::k_callTool, parameters, [this](const nlohmann::json& result, const std::string& error) { checkGraphicsCard(result, error); });
    }

    void BridgeTools::checkGraphicsCard(const nlohmann::json& status, const std::string& error)
    {
        if(!error.empty())
        {
            m_job->failure = std::format("The editor did not start well on this graphics card: {}. End of its log:\n{}", error, readLogTail(m_editorLog));
            closeEditor();
            return;
        }

        bool isRightCard = false;
        std::string names;

        try
        {
            const nlohmann::json values = nlohmann::json::parse(status.at("content").at(0).at("text").get<std::string>());
            const nlohmann::json& cards = values.at("graphics_card");
            isRightCard = cards.at("used") == m_job->graphicsCard;

            for(const nlohmann::json& name : cards.at("all"))
                names += (names.empty() ? "\"" : ", \"") + name.get<std::string>() + "\"";
        }
        catch(const nlohmann::json::exception&)
        {
            m_job->failure = "This editor does not say which graphics card it uses, start it without gpu. It is closed again";
            closeEditor();
            return;
        }

        if(isRightCard)
        {
            finishStart();
            return;
        }

        m_job->failure = std::format("The graphics card \"{}\" can not be used, there are {}. The editor is closed again", m_job->graphicsCard, names);
        closeEditor();
    }

    void BridgeTools::finishStart()
    {
        if(m_job->model.empty())
        {
            finish(describeStart(), false);
            return;
        }

        enter(Step::LoadingModel);

        const nlohmann::json parameters = {{"name", "load_model"}, {"arguments", {{"path", m_job->model}}}};

        m_link.call(remote::k_callTool, parameters, [this](const nlohmann::json& result, const std::string& error)
        {
            if(!error.empty())
            {
                finish(describeStart() + "\nLoading the model failed: " + error, true);
                return;
            }

            nlohmann::json combined = result;
            const nlohmann::json startedText = {{"type", "text"}, {"text", describeStart()}};
            combined["content"].insert(combined["content"].begin(), startedText);

            const ResultHandler onResult = std::move(m_job->onResult);
            m_job.reset();
            onResult(combined);
        });
    }

    std::string BridgeTools::describeStart() const
    {
        return std::format("The editor is running, process {}, port {}, {}", m_editor->getId(), m_link.getPort(), core::toUtf8(m_editorFile));
    }

    void BridgeTools::finish(const std::string& text, bool isError)
    {
        const ResultHandler onResult = std::move(m_job->onResult);
        m_job.reset();
        onResult(makeTextResult(text, isError));
    }
} //namespace vlx::bridge
