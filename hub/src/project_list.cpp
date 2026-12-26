#include "project_list.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"
#include "nlohmann/json.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <fstream>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace vlx::folio
{
    namespace
    {
        constexpr int k_formatVersion = 1;

        std::filesystem::path fromUtf8(const std::string& text)
        {
            return std::u8string(text.begin(), text.end());
        }

        bool isSameFile(const std::filesystem::path& left, const std::filesystem::path& right)
        {
            if(left.lexically_normal() == right.lexically_normal())
                return true;

            std::error_code error;
            return std::filesystem::equivalent(left, right, error) && !error;
        }

        int64_t getCurrentTime()
        {
            const auto now = std::chrono::system_clock::now().time_since_epoch();
            return std::chrono::duration_cast<std::chrono::seconds>(now).count();
        }

        std::vector<ProjectEntry> readEntries(std::istream& stream)
        {
            const nlohmann::json json = nlohmann::json::parse(stream);

            if(json.at("formatVersion").get<int>() != k_formatVersion)
                throw std::runtime_error("format version is not supported");

            std::vector<ProjectEntry> entries;

            for(const nlohmann::json& item : json.at("projects"))
            {
                ProjectEntry entry;
                entry.file = fromUtf8(item.at("file").get<std::string>());
                entry.name = item.at("name").get<std::string>();
                entry.lastOpened = item.at("lastOpened").get<int64_t>();
                entries.push_back(std::move(entry));
            }

            return entries;
        }
    } //namespace

    ProjectList::ProjectList(std::filesystem::path file) : m_file(std::move(file))
    {

    }

    bool ProjectList::load()
    {
        m_entries.clear();
        m_canSave = false;

        if(m_file.empty())
            return false;

        std::error_code error;
        const bool exists = std::filesystem::exists(m_file, error);

        if(error)
        {
            VLX_ERROR("Failed to look for {}: {}", core::toUtf8(m_file), error.message());
            return false;
        }

        if(!exists)
        {
            m_canSave = true;
            return true;
        }

        std::ifstream stream(m_file);

        if(!stream)
        {
            VLX_ERROR("Failed to open {}, changes to the project list will not be saved", core::toUtf8(m_file));
            return false;
        }

        try
        {
            m_entries = readEntries(stream);
            m_canSave = true;
            sort();
            return true;
        }
        catch(const std::exception& exception)
        {
            VLX_ERROR("Failed to read {}: {}", core::toUtf8(m_file), exception.what());
        }

        stream.close();

        std::filesystem::path backup = m_file;
        backup += ".bak";
        std::filesystem::rename(m_file, backup, error);

        if(error)
        {
            VLX_ERROR("Failed to back up {}, changes to the project list will not be saved: {}", core::toUtf8(m_file), error.message());
            return false;
        }

        VLX_WARN("The damaged project list was kept as {}", core::toUtf8(backup));
        m_canSave = true;
        return false;
    }

    bool ProjectList::add(const project::Project& project)
    {
        if(const auto entry = find(project.file); entry != m_entries.end())
        {
            if(entry->name == project.name)
                return true;

            entry->name = project.name;
            return save();
        }

        m_entries.push_back({project.file.lexically_normal(), project.name, 0});
        sort();
        return save();
    }

    bool ProjectList::remove(const std::filesystem::path& file)
    {
        const auto entry = find(file);

        if(entry == m_entries.end())
            return false;

        m_entries.erase(entry);
        return save();
    }

    bool ProjectList::markOpened(const std::filesystem::path& file)
    {
        const auto entry = find(file);

        if(entry == m_entries.end())
            return false;

        entry->lastOpened = getCurrentTime();
        sort();
        return save();
    }

    const std::vector<ProjectEntry>& ProjectList::getEntries() const
    {
        return m_entries;
    }

    std::vector<ProjectEntry>::iterator ProjectList::find(const std::filesystem::path& file)
    {
        return std::find_if(m_entries.begin(), m_entries.end(), [&file](const ProjectEntry& entry)
        {
            return isSameFile(entry.file, file);
        });
    }

    void ProjectList::sort()
    {
        std::stable_sort(m_entries.begin(), m_entries.end(), [](const ProjectEntry& left, const ProjectEntry& right)
        {
            const bool leftIsNew = left.lastOpened == 0;
            const bool rightIsNew = right.lastOpened == 0;

            if(leftIsNew != rightIsNew)
                return leftIsNew;

            return left.lastOpened > right.lastOpened;
        });
    }

    bool ProjectList::save() const
    {
        if(!m_canSave)
        {
            VLX_WARN("The project list was not saved");
            return false;
        }

        std::filesystem::path temporary = m_file;
        temporary += ".tmp";

        try
        {
            nlohmann::ordered_json json;
            json["formatVersion"] = k_formatVersion;
            json["projects"] = nlohmann::ordered_json::array();

            for(const ProjectEntry& entry : m_entries)
            {
                nlohmann::ordered_json item;
                item["file"] = core::toUtf8(entry.file.generic_u8string());
                item["name"] = entry.name;
                item["lastOpened"] = entry.lastOpened;
                json["projects"].push_back(std::move(item));
            }

            const std::string text = json.dump(4);

            std::filesystem::create_directories(m_file.parent_path());

            std::ofstream stream(temporary);
            stream << text << '\n';
            stream.close();

            if(!stream)
                throw std::runtime_error("write failed");

            std::filesystem::rename(temporary, m_file);
            return true;
        }
        catch(const std::exception& exception)
        {
            std::error_code error;
            std::filesystem::remove(temporary, error);

            VLX_ERROR("Failed to save {}: {}", core::toUtf8(m_file), exception.what());
            return false;
        }
    }
} //namespace vlx::folio
