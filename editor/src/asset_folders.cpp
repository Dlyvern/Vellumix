#include "asset_folders.hpp"

#include "engine/assets/material_file.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/scene_file.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/text.hpp"

#include <algorithm>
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

    void AssetFolders::rebuild(const engine::assets::AssetDatabase& database)
    {
        m_folders.clear();
        addFolder("");

        database.eachAsset([&](engine::assets::AssetId id, const std::filesystem::path& path)
        {
            if(path.extension() == engine::k_sceneExtension)
                addFile(ItemType::Scene, path, database.getRoot(), id.toString());
            else if(engine::assets::isSupportedModel(path))
                addFile(ItemType::Model, path, database.getRoot(), id.toString());
            else if(path.extension() == engine::assets::k_materialExtension)
                addFile(ItemType::Material, path, database.getRoot(), id.toString());
        });

        database.eachTexture([&](const std::filesystem::path& path) { addFile(ItemType::Texture, path, database.getRoot()); });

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

        if(key.empty())
            return;

        const std::string parent = getParent(key);
        addFolder(parent);
        m_folders[parent].folders.push_back(key);
    }

    void AssetFolders::addFile(ItemType type, const std::filesystem::path& path, const std::filesystem::path& root, std::string id)
    {
        Item item;
        item.type = type;
        item.key = core::toUtf8(path.lexically_relative(root).generic_u8string());
        item.name = core::toUtf8(path.stem());
        item.path = path;
        item.id = std::move(id);

        const std::string folder = getParent(item.key);
        addFolder(folder);
        m_folders[folder].files.push_back(std::move(item));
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
