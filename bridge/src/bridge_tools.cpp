#include "bridge_tools.hpp"

#include "editor_link.hpp"

#include "vellumix/remote/protocol.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include <utility>
#include <vector>

namespace vlx::bridge
{
    namespace
    {
        constexpr std::chrono::seconds k_closeTimeout{5};
        constexpr std::chrono::seconds k_startTimeout{60};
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
                "description": "Start the Vellumix editor and wait until it answers. Fails if an editor is already connected. The editor keeps running when this session ends.",
                "inputSchema": {
                    "type": "object",
                    "properties": {
                        "configuration": {"type": "string", "enum": ["Debug", "Release", "RelWithDebInfo"], "description": "Build to start, default the last one used, at first Debug. Debug has Vulkan validation, use Release for timings"},
                        "model": {"type": "string", "description": "Absolute path of a model file to load after the start"}
                    }
                }
            },
            {
                "name": "editor_stop",
                "description": "Close the editor that editor_launch or editor_rebuild started. Never closes an editor the user started.",
                "inputSchema": {"type": "object", "properties": {}}
            },
            {
                "name": "editor_rebuild",
                "description": "Close the editor if this session started it, build it with CMake and start it again. Returns the compiler errors if the build fails; the editor is closed then. Refuses while an editor started by the user is connected. Unsaved scene changes are lost.",
                "inputSchema": {
                    "type": "object",
                    "properties": {
                        "configuration": {"type": "string", "enum": ["Debug", "Release", "RelWithDebInfo"], "description": "Default the last one used, at first Debug"},
                        "model": {"type": "string", "description": "Absolute path of a model file to load after the start"}
                    }
                }
            },
            {
                "name": "editor_connection",
                "description": "Whether an editor is connected, who started it, its process id and the end of its log.",
                "inputSchema": {"type": "object", "properties": {}}
            }
        ])";

        std::filesystem::path toPath(std::string_view text)
        {
            return std::u8string(text.begin(), text.end());
        }

        std::filesystem::path getLogPath(std::string_view name)
        {
            return toPath(VLX_BRIDGE_BUILD_DIR) / "bridge" / toPath(name);
        }

        std::filesystem::path getEditorPath(std::string_view configuration)
        {
            std::filesystem::path path = toPath(VLX_BRIDGE_BUILD_DIR) / "editor";

            if(VLX_BRIDGE_MULTI_CONFIG)
                path /= toPath(configuration);

            return path / toPath(VLX_BRIDGE_EDITOR_FILE);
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

    BridgeTools::BridgeTools(EditorLink& link) : m_link(link)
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

    BridgeTools::Job BridgeTools::makeLaunchJob(const nlohmann::json& arguments, ResultHandler onResult) const
    {
        Job job;
        job.configuration = arguments.value("configuration", m_configuration);
        job.model = arguments.value("model", std::string());
        job.onResult = std::move(onResult);

        if(std::find(k_configurations.begin(), k_configurations.end(), job.configuration) == k_configurations.end())
            throw std::invalid_argument(std::format("Unknown configuration \"{}\"", job.configuration));

        return job;
    }

    void BridgeTools::launch(const nlohmann::json& arguments, ResultHandler onResult)
    {
        if(isEditorRunning() || m_link.connect())
        {
            onResult(makeTextResult("An editor is already running", true));
            return;
        }

        m_job = makeLaunchJob(arguments, std::move(onResult));

        startEditor();
    }

    void BridgeTools::stop(ResultHandler onResult)
    {
        if(!isEditorRunning())
        {
            onResult(makeTextResult(m_link.isConnected() ? "The connected editor was not started by this session, so it stays open" : "No editor was started by this session", true));
            return;
        }

        m_job = Job{};
        m_job->onResult = std::move(onResult);
        m_editor->requestClose();
        enter(Step::Stopping);
    }

    void BridgeTools::rebuild(const nlohmann::json& arguments, ResultHandler onResult)
    {
        const bool ownsEditor = isEditorRunning();

        if(!ownsEditor && m_link.connect())
        {
            onResult(makeTextResult("The connected editor was not started by this session. Ask the user to close it first", true));
            return;
        }

        m_job = makeLaunchJob(arguments, std::move(onResult));
        m_job->build = true;

        if(!ownsEditor)
        {
            startBuild();
            return;
        }

        m_editor->requestClose();
        enter(Step::Stopping);
    }

    std::string BridgeTools::describeConnection() const
    {
        const bool ownsEditor = isEditorRunning();

        std::string text = m_link.isConnected() ? std::format("Connected on port {}", m_link.getPort()) : std::format("No editor answers on port {}", m_link.getPort());

        if(ownsEditor)
            text += std::format("\nStarted by this session, process {}, {}", m_editor->getId(), m_configuration);
        else if(m_link.isConnected())
            text += "\nStarted by the user or another session, its log is not available";

        if(!m_editor)
            return text;

        if(!ownsEditor)
            text += std::format("\nThe editor started by this session has exited with code {}", m_editor->getExitCode());

        return text + "\n\nEnd of its log:\n" + readLogTail(getLogPath("editor.log"));
    }

    bool BridgeTools::isEditorRunning() const
    {
        return m_editor && m_editor->isRunning();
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
            m_editor.reset();
            m_link.disconnect();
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
            startBuild();
        else
            finish("The editor is closed", false);
    }

    void BridgeTools::startBuild()
    {
        ChildProcessDesc desc;
        desc.executable = toPath(VLX_BRIDGE_CMAKE);
        desc.arguments = {"--build", VLX_BRIDGE_BUILD_DIR, "--target", "vellumix_editor", "--config", m_job->configuration};
        desc.workingDirectory = toPath(VLX_BRIDGE_SOURCE_DIR);
        desc.logFile = getLogPath("build.log");

        m_build = ChildProcess::start(desc);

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
            finish("The build failed:\n" + readBuildErrors(getLogPath("build.log")), true);
            return;
        }

        startEditor();
    }

    void BridgeTools::startEditor()
    {
        ChildProcessDesc desc;
        desc.executable = getEditorPath(m_job->configuration);
        desc.arguments = {"--no-focus", "--port", std::to_string(m_link.getPort())};
        desc.workingDirectory = toPath(VLX_BRIDGE_SOURCE_DIR);
        desc.logFile = getLogPath("editor.log");

        std::error_code error;

        if(!std::filesystem::exists(desc.executable, error))
        {
            finish(std::format("There is no {} build of the editor yet, use editor_rebuild", m_job->configuration), true);
            return;
        }

        m_editor = ChildProcess::start(desc);

        if(!m_editor)
        {
            finish("Failed to start the editor", true);
            return;
        }

        m_configuration = m_job->configuration;
        enter(Step::Starting);
    }

    void BridgeTools::updateStarting()
    {
        if(!m_editor->isRunning())
        {
            finish(std::format("The editor exited with code {}. End of its log:\n{}", m_editor->getExitCode(), readLogTail(getLogPath("editor.log"))), true);
            return;
        }

        if(!m_link.isConnected())
        {
            if(Clock::now() - m_job->stepStart > k_startTimeout)
                finish("The editor started but does not answer. End of its log:\n" + readLogTail(getLogPath("editor.log")), true);

            return;
        }

        const std::string started = std::format("The editor is running, process {}, {}", m_editor->getId(), m_configuration);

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
