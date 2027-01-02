#include "asset_folders.hpp"

#include "engine/assets/material_file.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/scene_file.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include <algorithm>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    namespace
    {
        bool lessIgnoreCase(std::string_view left, std::string_view right)
        {
            return std::ranges::lexicographical_compare(left, right, [](char a, char b)
            {
                return static_cast<unsigned char>(core::toLower(a)) < static_cast<unsigned char>(core::toLower(b));
            });
        }
    } //namespace

    std::string AssetFolders::getParent(const std::string& key)
    {
        const size_t slash = key.rfind('/');
        return slash == std::string::npos ? std::string() : key.substr(0, slash);
    }

    std::string AssetFolders::getShownPath(const std::filesystem::path& folder, const std::filesystem::path& root)
    {
        const std::filesystem::path relative = folder.lexically_relative(root);
        return relative == "." ? "Content" : "Content/" + core::toUtf8(relative.generic_u8string());
    }

    bool AssetFolders::isTopFolder(const std::string& key)
    {
        return key == k_contentKey || key == k_scriptsKey;
    }

    bool AssetFolders::isInScripts(const std::string& key)
    {
        return key.starts_with(k_scriptsKey);
    }

    void AssetFolders::rebuild(const engine::assets::AssetDatabase& database, const std::filesystem::path& scripts)
    {
        m_assets = database.getRoot();
        m_scripts = scripts;

        m_folders.clear();
        addFolder(k_contentKey);
        addFolder(k_scriptsKey);

        database.eachAsset([&](engine::assets::AssetId id, const std::filesystem::path& path)
        {
            if(path.extension() == engine::k_sceneExtension)
                addFile(ItemType::Scene, path, id.toString());
            else if(engine::assets::isSupportedModel(path))
                addFile(ItemType::Model, path, id.toString());
            else if(path.extension() == engine::assets::k_materialExtension)
                addFile(ItemType::Material, path, id.toString());
        });

        database.eachTexture([&](const std::filesystem::path& path) { addFile(ItemType::Texture, path); });
        addScripts();

        for(auto& [key, folder] : m_folders)
        {
            std::ranges::sort(folder.folders, lessIgnoreCase);
            std::ranges::sort(folder.files, lessIgnoreCase, &Item::key);
        }
    }

    void AssetFolders::clear()
    {
        m_folders.clear();
    }

    std::string AssetFolders::getKey(const std::filesystem::path& path) const
    {
        const std::filesystem::path script = path.lexically_relative(m_scripts);

        if(!script.empty() && *script.begin() != "..")
            return std::string(k_scriptsKey) + "/" + core::toUtf8(script.generic_u8string());

        return core::toUtf8(path.lexically_relative(m_assets).generic_u8string());
    }

    bool AssetFolders::contains(const std::string& key) const
    {
        return m_folders.contains(key);
    }

    const AssetFolders::Folder& AssetFolders::get(const std::string& key) const
    {
        return m_folders.at(key);
    }

    std::vector<std::string> AssetFolders::getKeys() const
    {
        std::vector<std::string> keys;
        keys.reserve(m_folders.size());

        for(const auto& [key, folder] : m_folders)
            keys.push_back(key);

        return keys;
    }

    std::vector<AssetFolders::Item> AssetFolders::findItems(const std::string& key, std::string_view search) const
    {
        std::vector<Item> items;
        collectItems(key, search, items);
        std::ranges::stable_partition(items, [](const Item& item) { return item.type == ItemType::Folder; });
        return items;
    }

    void AssetFolders::addFolder(const std::string& key)
    {
        if(m_folders.contains(key))
            return;

        m_folders[key].name = key.empty() ? "Content" : key.substr(key.rfind('/') + 1);

        if(isTopFolder(key))
            return;

        const std::string parent = getParent(key);
        addFolder(parent);
        m_folders[parent].folders.push_back(key);
    }

    void AssetFolders::addFile(ItemType type, const std::filesystem::path& path, std::string id, std::filesystem::path header)
    {
        Item item;
        item.type = type;
        item.key = getKey(path);
        item.name = core::toUtf8(path.stem());
        item.path = path;
        item.id = std::move(id);
        item.header = std::move(header);

        const std::string folder = getParent(item.key);
        addFolder(folder);
        m_folders[folder].files.push_back(std::move(item));
    }

    void AssetFolders::addScripts()
    {
        struct Script
        {
            std::filesystem::path source;
            std::filesystem::path header;
        };

        std::map<std::filesystem::path, Script> scripts;
        std::error_code error;

        for(std::filesystem::recursive_directory_iterator entry(m_scripts, error), end; !error && entry != end; entry.increment(error))
        {
            const std::filesystem::path& file = entry->path();
            const std::filesystem::path extension = file.extension();
            const bool isHeader = extension == ".hpp" || extension == ".h";
            std::error_code ignored;

            if((!isHeader && extension != ".cpp") || !entry->is_regular_file(ignored))
                continue;

            Script& script = scripts[file.parent_path() / file.stem()];
            (isHeader ? script.header : script.source) = file;
        }

        for(const auto& [place, script] : scripts)
        {
            if(script.source.empty())
                addFile(ItemType::Script, script.header);
            else
                addFile(ItemType::Script, script.source, {}, script.header);
        }
    }

    void AssetFolders::collectItems(const std::string& key, std::string_view search, std::vector<Item>& items) const
    {
        const Folder& folder = get(key);

        for(const std::string& childKey : folder.folders)
        {
            const Folder& child = get(childKey);

            if(core::containsIgnoreCase(child.name, search))
                items.push_back({ItemType::Folder, childKey, child.name});

            if(!search.empty())
                collectItems(childKey, search, items);
        }

        for(const Item& file : folder.files)
            if(core::containsIgnoreCase(file.name, search))
                items.push_back(file);
    }
} //namespace vlx::editor
