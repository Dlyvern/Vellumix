#ifndef VLX_EDITOR_TOOLS_FOLDER_COMPARISON_HPP
#define VLX_EDITOR_TOOLS_FOLDER_COMPARISON_HPP

#include "tool_result.hpp"

#include "image.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <deque>
#include <filesystem>
#include <future>
#include <optional>
#include <string>

namespace vlx::core
{
    class ThreadPool;
}

namespace vlx::editor::tools
{
    class FolderComparison
    {
    public:
        FolderComparison(const std::filesystem::path& first, const std::filesystem::path& second, core::ThreadPool& threadPool);

        std::optional<ToolResult> update();

    private:
        struct Pair
        {
            std::string name;
            std::string problem;
            uint64_t pixels{0};
            ImageDifference difference;
        };

        static Pair comparePair(const std::filesystem::path& first, const std::filesystem::path& second);
        void addToResult(const Pair& pair);

        std::deque<std::future<Pair>> m_comparing;

        uint32_t m_identical{0};
        nlohmann::json m_different = nlohmann::json::array();
        nlohmann::json m_problems = nlohmann::json::array();
    };
} //namespace vlx::editor::tools

#endif //VLX_EDITOR_TOOLS_FOLDER_COMPARISON_HPP
