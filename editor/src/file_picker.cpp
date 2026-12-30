#include "file_picker.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"
#include "vellumix/ui/tree_view.hpp"

#include <algorithm>
#include <format>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace vlx::editor
{
    FilePicker::FilePicker(const engine::assets::AssetDatabase& database, AssetPictures& pictures, Look look) : ListPicker(look.searchText, look.width), m_database(database), m_pictures(pictures), m_look(std::move(look))
    {
        constexpr float k_rowHeight = 42.0f;
        constexpr float k_shownRows = 9.0f;

        getList().setRowHeight(k_rowHeight);
        getList().setSize({0.0f, k_rowHeight * k_shownRows});
    }

    void FilePicker::setFile(std::optional<std::filesystem::path> file)
    {
        m_file = std::move(file);
    }

    void FilePicker::update()
    {
        if(isOpen())
            m_shown.update(getList(), m_pictures, [this](size_t index) { return index < m_files.size() ? &m_files[index] : nullptr; });
        else
            m_shown.clear(getList());
    }

    void FilePicker::fill()
    {
        struct Entry
        {
            std::string name;
            std::string key;
            std::filesystem::path path;
        };

        std::vector<Entry> entries;
        std::unordered_map<std::string, size_t> nameCounts;

        for(std::filesystem::path& path : findFiles(m_database))
        {
            Entry& entry = entries.emplace_back();
            entry.name = core::toUtf8(m_look.showsExtension ? path.filename() : path.stem());
            entry.key = core::toLower(entry.name);
            entry.path = std::move(path);
            ++nameCounts[entry.key];
        }

        std::ranges::sort(entries, [](const Entry& a, const Entry& b) { return std::tie(a.key, a.path) < std::tie(b.key, b.path); });
        m_files.clear();
        m_shown.forget();

        for(Entry& entry : entries)
        {
            const std::string folder = core::toUtf8(entry.path.parent_path().lexically_relative(m_database.getRoot()).generic_u8string());
            const bool needsFolder = nameCounts[entry.key] > 1;

            addItem(needsFolder ? std::format("{} ({})", entry.name, folder) : entry.name, entry.path == m_file).setIcon(m_look.icon);
            m_files.push_back(std::move(entry.path));
        }

        if(m_files.empty())
            addItem(m_look.emptyText, false).setDim(true);
    }

    void FilePicker::pick(size_t index)
    {
        if(index >= m_files.size())
            return;

        m_file = m_files[index];

        if(onPicked)
            onPicked(*m_file);
    }
} //namespace vlx::editor
