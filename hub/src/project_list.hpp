#ifndef VLX_FOLIO_PROJECT_LIST_HPP
#define VLX_FOLIO_PROJECT_LIST_HPP

#include "vellumix/project/project.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace vlx::folio
{
    struct ProjectEntry
    {
        std::filesystem::path file;
        std::string name;
        int64_t lastOpened{0};
    };

    class ProjectList
    {
    public:
        explicit ProjectList(std::filesystem::path file);

        bool load();
        bool reloadIfChanged();
        bool add(const project::Project& project);
        bool remove(const std::filesystem::path& file);
        bool markOpened(const std::filesystem::path& file);

        const std::vector<ProjectEntry>& getEntries() const;

    private:
        std::vector<ProjectEntry>::iterator find(const std::filesystem::path& file);
        void sort();
        bool save();
        std::filesystem::file_time_type getSavedTime() const;

        std::filesystem::path m_file;
        std::filesystem::file_time_type m_savedTime;
        std::vector<ProjectEntry> m_entries;
        bool m_canSave{false};
    };
} //namespace vlx::folio

#endif //VLX_FOLIO_PROJECT_LIST_HPP
