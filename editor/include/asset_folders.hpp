#ifndef VLX_EDITOR_ASSET_FOLDERS_HPP
#define VLX_EDITOR_ASSET_FOLDERS_HPP

#include "engine/assets/asset_database.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    class AssetFolders
    {
    public:
        enum class ItemType
        {
            Folder,
            Model,
            Scene
        };

        struct Item
        {
            ItemType type{ItemType::Folder};
            std::string key;
            std::string name;
            std::filesystem::path path;
            std::string id;
            uintmax_t size{0};

            bool operator==(const Item&) const = default;
        };

        struct Folder
        {
            std::string name;
            std::vector<std::string> folders;
            std::vector<Item> files;
        };

        static std::string getParent(const std::string& key);

        void rebuild(const engine::assets::AssetDatabase& database);
        void clear();

        bool contains(const std::string& key) const;
        const Folder& get(const std::string& key) const;
        std::vector<std::string> getKeys() const;
        std::vector<Item> findItems(const std::string& key, std::string_view search) const;

    private:
        void addFolder(const std::string& key);
        void collectItems(const std::string& key, std::string_view search, std::vector<Item>& items) const;

        std::map<std::string, Folder> m_folders;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_ASSET_FOLDERS_HPP
