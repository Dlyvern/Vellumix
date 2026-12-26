#include "tools/folder_comparison.hpp"

#include "tools/json_convert.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/thread_pool.hpp"

#include <chrono>
#include <format>
#include <set>
#include <stdexcept>

namespace vlx::editor::tools
{
    FolderComparison::FolderComparison(const std::filesystem::path& first, const std::filesystem::path& second, core::ThreadPool& threadPool)
    {
        std::set<std::filesystem::path> names;

        for(const std::filesystem::path& folder : {first, second})
        {
            if(!std::filesystem::is_directory(folder))
                throw std::invalid_argument(std::format("Folder not found: {}", core::toUtf8(folder)));

            for(const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder))
            {
                if(entry.is_regular_file() && entry.path().extension() == ".png")
                    names.insert(entry.path().filename());
            }
        }

        if(names.empty())
            throw std::invalid_argument("There are no PNG files in these folders");

        for(const std::filesystem::path& name : names)
        {
            m_comparing.push_back(threadPool.submit([firstFile = first / name, secondFile = second / name]
            {
                return comparePair(firstFile, secondFile);
            }));
        }
    }

    std::optional<ToolResult> FolderComparison::update()
    {
        while(!m_comparing.empty())
        {
            if(m_comparing.front().wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return std::nullopt;

            addToResult(m_comparing.front().get());
            m_comparing.pop_front();
        }

        return toResult({{"compared", m_identical + m_different.size()}, {"identical", m_identical}, {"different", m_different}, {"problems", m_problems}});
    }

    FolderComparison::Pair FolderComparison::comparePair(const std::filesystem::path& first, const std::filesystem::path& second)
    {
        Pair pair;
        pair.name = core::toUtf8(first.filename());

        for(const std::filesystem::path& file : {first, second})
        {
            if(!std::filesystem::exists(file))
            {
                pair.problem = std::format("Missing in {}", core::toUtf8(file.parent_path()));
                return pair;
            }
        }

        const std::optional<Image> firstImage = readPng(first);
        const std::optional<Image> secondImage = readPng(second);

        if(!firstImage || !secondImage)
        {
            pair.problem = "Could not be read";
            return pair;
        }

        const std::optional<ImageDifference> difference = compareImages(*firstImage, *secondImage);

        if(!difference)
        {
            pair.problem = std::format("Sizes differ: {}x{} and {}x{}", firstImage->width, firstImage->height, secondImage->width, secondImage->height);
            return pair;
        }

        pair.pixels = uint64_t(firstImage->width) * firstImage->height;
        pair.difference = *difference;
        return pair;
    }

    void FolderComparison::addToResult(const Pair& pair)
    {
        if(!pair.problem.empty())
            m_problems.push_back({{"file", pair.name}, {"problem", pair.problem}});
        else if(pair.difference.pixels == 0)
            ++m_identical;
        else
            m_different.push_back({{"file", pair.name}, {"different_pixels", pair.difference.pixels}, {"pixels", pair.pixels}, {"largest_difference", pair.difference.largest}});
    }
} //namespace vlx::editor::tools
