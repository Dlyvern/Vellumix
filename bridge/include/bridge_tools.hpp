#ifndef VLX_BRIDGE_BRIDGE_TOOLS_HPP
#define VLX_BRIDGE_BRIDGE_TOOLS_HPP

#include "vellumix/platform/child_process.hpp"

#include <nlohmann/json_fwd.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace vlx::bridge
{
    class EditorLink;

    class BridgeTools
    {
    public:
        using ResultHandler = std::function<void(const nlohmann::json& result)>;

        BridgeTools(EditorLink& link, const std::filesystem::path& editorsFolder);

        nlohmann::json list() const;
        bool contains(std::string_view name) const;
        void call(std::string_view name, const nlohmann::json& arguments, ResultHandler onResult);

        void poll();
        bool isBusy() const;

        void closeHiddenEditor();

    private:
        using Clock = std::chrono::steady_clock;

        enum class Step
        {
            Stopping,
            Starting,
            CheckingGraphicsCard,
            LoadingModel
        };

        struct Job
        {
            Step step{Step::Starting};
            Clock::time_point stepStart;
            bool visible{false};
            uint16_t port{0};
            std::string configuration;
            std::filesystem::path executable;
            std::filesystem::path project;
            std::filesystem::path workingDirectory;
            std::string graphicsCard;
            std::string model;
            size_t logSize{0};
            std::string failure;
            ResultHandler onResult;
        };

        static std::filesystem::path readPath(const nlohmann::json& arguments, const char* name);
        static std::filesystem::path readExecutable(const nlohmann::json& arguments);
        static std::filesystem::path readProject(const nlohmann::json& arguments);
        std::string readConfiguration(const nlohmann::json& arguments) const;
        uint16_t readPort(const nlohmann::json& arguments) const;
        std::filesystem::path getEditorFile(const std::string& configuration) const;

        void launch(const nlohmann::json& arguments, ResultHandler onResult);
        void stop(ResultHandler onResult);
        std::string describeConnection() const;

        bool isEditorRunning() const;
        void returnToDefaultPort();
        void enter(Step step);
        void closeEditor();
        void updateStopping();
        void updateStarting();
        void startEditor();
        void checkGraphicsCard(const nlohmann::json& status, const std::string& error);
        void finishStart();
        std::string describeStart() const;
        void finish(const std::string& text, bool isError);

        EditorLink& m_link;
        uint16_t m_defaultPort{0};
        std::filesystem::path m_editorsFolder;

        std::unique_ptr<platform::ChildProcess> m_editor;
        std::filesystem::path m_editorFile;
        std::filesystem::path m_editorLog;
        bool m_editorVisible{false};

        std::string m_configuration{"Debug"};
        std::optional<Job> m_job;
    };

    nlohmann::json makeTextResult(const std::string& text, bool isError);
} //namespace vlx::bridge

#endif //VLX_BRIDGE_BRIDGE_TOOLS_HPP
