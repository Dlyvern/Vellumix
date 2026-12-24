#ifndef VLX_BRIDGE_BRIDGE_TOOLS_HPP
#define VLX_BRIDGE_BRIDGE_TOOLS_HPP

#include "child_process.hpp"

#include <nlohmann/json_fwd.hpp>

#include <chrono>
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

        explicit BridgeTools(EditorLink& link);

        nlohmann::json list() const;
        bool contains(std::string_view name) const;
        void call(std::string_view name, const nlohmann::json& arguments, ResultHandler onResult);

        void poll();
        bool isBusy() const;

    private:
        using Clock = std::chrono::steady_clock;

        enum class Step
        {
            Stopping,
            Building,
            Starting,
            LoadingModel
        };

        struct Job
        {
            Step step{Step::Starting};
            Clock::time_point stepStart;
            bool build{false};
            std::string configuration;
            std::string model;
            ResultHandler onResult;
        };

        Job makeLaunchJob(const nlohmann::json& arguments, ResultHandler onResult) const;
        void launch(const nlohmann::json& arguments, ResultHandler onResult);
        void stop(ResultHandler onResult);
        void rebuild(const nlohmann::json& arguments, ResultHandler onResult);
        std::string describeConnection() const;

        bool isEditorRunning() const;
        void enter(Step step);
        void updateStopping();
        void updateBuilding();
        void updateStarting();
        void afterStopped();
        void startBuild();
        void startEditor();
        void finish(const std::string& text, bool isError);

        EditorLink& m_link;
        std::unique_ptr<ChildProcess> m_editor;
        std::unique_ptr<ChildProcess> m_build;
        std::string m_configuration{"Debug"};
        std::optional<Job> m_job;
    };

    nlohmann::json makeTextResult(const std::string& text, bool isError);
} //namespace vlx::bridge

#endif //VLX_BRIDGE_BRIDGE_TOOLS_HPP
