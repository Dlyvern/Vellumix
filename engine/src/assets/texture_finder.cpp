#include "assets/texture_finder.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include <algorithm>
#include <cstddef>
#include <system_error>
#include <unordered_map>
#include <unordered_set>

namespace vlx::engine::assets
{
    TextureFinder::TextureFinder(const std::filesystem::path& model)
    {
        const std::filesystem::path folder = model.parent_path();

        for(const std::filesystem::path& candidate : {getMediaFolder(model), folder, folder / "textures", folder / "Textures"})
        {
            std::error_code error;

            if(candidate == folder || std::filesystem::is_directory(candidate, error))
                m_folders.push_back(candidate);
        }
    }

    std::filesystem::path TextureFinder::find(std::string_view originalPath) const
    {
        const std::vector<std::filesystem::path> parts = getParts(originalPath);

        for(const std::filesystem::path& folder : m_folders)
        {
            for(size_t count = parts.size(); count > 0; --count)
            {
                std::filesystem::path file = folder / joinLast(parts, count);
                std::error_code error;

                if(std::filesystem::is_regular_file(file, error))
                    return file;
            }
        }

        return {};
    }

    std::filesystem::path TextureFinder::getMediaFolder(const std::filesystem::path& model)
    {
        std::filesystem::path folder = model;
        folder.replace_extension(".fbm");
        return folder;
    }

    std::vector<std::filesystem::path> TextureFinder::chooseNames(std::span<const std::string> originalPaths)
    {
        std::vector<std::vector<std::filesystem::path>> parts;
        parts.reserve(originalPaths.size());

        std::unordered_map<std::string, std::vector<size_t>> sameNames;

        for(const std::string& originalPath : originalPaths)
        {
            parts.push_back(getParts(originalPath));
            sameNames[toKey(joinLast(parts.back(), 1))].push_back(parts.size() - 1);
        }

        std::vector<std::filesystem::path> names(originalPaths.size());

        for(const auto& [name, group] : sameNames)
        {
            const auto areDifferent = [&](size_t count)
            {
                std::unordered_set<std::string> used;
                return std::ranges::all_of(group, [&](size_t index) { return used.insert(toKey(joinLast(parts[index], count))).second; });
            };

            const size_t longest = std::ranges::max(group, {}, [&](size_t index) { return parts[index].size(); });
            size_t count = 1;

            while(count < parts[longest].size() && !areDifferent(count))
                ++count;

            for(const size_t index : group)
                names[index] = joinLast(parts[index], count);
        }

        return names;
    }

    std::vector<std::filesystem::path> TextureFinder::getParts(std::string_view originalPath)
    {
        constexpr std::string_view k_slashes = "/\\";
        constexpr std::string_view k_forbidden = "<>:\"|?*";

        std::vector<std::filesystem::path> parts;

        for(size_t start = 0; start < originalPath.size();)
        {
            const size_t end = std::min(originalPath.find_first_of(k_slashes, start), originalPath.size());
            std::string part(originalPath.substr(start, end - start));
            start = end + 1;

            if(part == "..")
                parts.clear();

            if(part.empty() || part == "." || part == ".." || (parts.empty() && part.ends_with(':')))
                continue;

            std::ranges::replace_if(part, [k_forbidden](char character) { return k_forbidden.find(character) != std::string_view::npos || static_cast<unsigned char>(character) < ' '; }, '_');
            parts.push_back(core::fromUtf8(part));
        }

        return parts;
    }

    std::filesystem::path TextureFinder::joinLast(std::span<const std::filesystem::path> parts, size_t count)
    {
        std::filesystem::path path;

        for(const std::filesystem::path& part : parts.last(std::min(count, parts.size())))
            path /= part;

        return path;
    }

    std::string TextureFinder::toKey(const std::filesystem::path& name)
    {
        return core::toLower(core::toUtf8(name));
    }
} //namespace vlx::engine::assets
