#include "asset_folders.hpp"
#include "test_folder.hpp"

#include "engine/assets/asset_database.hpp"

#include "vellumix/core/path.hpp"

#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <vector>

namespace vlx::tests
{
    using editor::AssetFolders;
    using engine::assets::AssetDatabase;

    static AssetFolders findFolders(const TestFolder& folder, AssetDatabase& database)
    {
        std::filesystem::create_directories(folder.getPath() / "assets");
        REQUIRE(database.scan(folder.getPath() / "assets"));

        AssetFolders folders;
        folders.rebuild(database, folder.getPath() / "scripts");
        return folders;
    }

    static std::vector<std::string> getNames(const std::vector<AssetFolders::Item>& items)
    {
        std::vector<std::string> names;

        for(const AssetFolders::Item& item : items)
            names.push_back(item.name);

        return names;
    }

    TEST_CASE("Content Browser: a script is one item, no matter how many files it has")
    {
        const TestFolder folder;
        const std::filesystem::path source = folder.write("scripts/door_opener.cpp", "code");
        const std::filesystem::path header = folder.write("scripts/door_opener.hpp", "class");
        const std::filesystem::path alone = folder.write("scripts/Spinner.hpp", "class");
        const std::filesystem::path game = folder.write("scripts/game.cpp", "code");
        folder.write("scripts/notes.txt", "notes");

        AssetDatabase database;
        const std::vector<AssetFolders::Item> items = findFolders(folder, database).findItems(AssetFolders::k_scriptsKey, "");

        REQUIRE(getNames(items) == std::vector<std::string>{"door_opener", "game", "Spinner"});

        for(const AssetFolders::Item& item : items)
            CHECK(item.type == AssetFolders::ItemType::Script);

        CHECK(items[0].path == source);
        CHECK(items[0].header == header);
        CHECK(items[1].path == game);
        CHECK(items[1].header.empty());
        CHECK(items[2].path == alone);
        CHECK(items[2].header.empty());
    }

    TEST_CASE("Content Browser: scripts have a top folder of their own beside the assets")
    {
        const TestFolder folder;
        folder.write("assets/Scripts/wood.png", "wood");
        folder.write("scripts/game.cpp", "code");
        folder.write("scripts/enemies/far/zombie.hpp", "class");

        AssetDatabase database;
        const AssetFolders folders = findFolders(folder, database);

        CHECK(getNames(folders.findItems(AssetFolders::k_contentKey, "")) == std::vector<std::string>{"Scripts"});
        CHECK(getNames(folders.findItems("Scripts", "")) == std::vector<std::string>{"wood"});
        CHECK(getNames(folders.findItems(AssetFolders::k_scriptsKey, "")) == std::vector<std::string>{"enemies", "game"});
        CHECK(getNames(folders.findItems("/Scripts/enemies/far", "")) == std::vector<std::string>{"zombie"});

        CHECK(AssetFolders::isTopFolder(AssetFolders::k_contentKey));
        CHECK(AssetFolders::isTopFolder(AssetFolders::k_scriptsKey));
        CHECK_FALSE(AssetFolders::isTopFolder("Scripts"));
        CHECK_FALSE(AssetFolders::isInScripts("Scripts"));
        CHECK(AssetFolders::isInScripts("/Scripts/enemies"));
        CHECK(AssetFolders::getParent("/Scripts/enemies") == AssetFolders::k_scriptsKey);
    }

    TEST_CASE("Content Browser: the search stays in its top folder")
    {
        const TestFolder folder;
        folder.write("assets/maps/door.png", "door");
        folder.write("scripts/enemies/door_opener.cpp", "code");

        AssetDatabase database;
        const AssetFolders folders = findFolders(folder, database);

        CHECK(getNames(folders.findItems(AssetFolders::k_contentKey, "DOOR")) == std::vector<std::string>{"door"});
        CHECK(getNames(folders.findItems(AssetFolders::k_scriptsKey, "DOOR")) == std::vector<std::string>{"door_opener"});
    }

    TEST_CASE("Content Browser: a file is found again by its path, also with foreign letters")
    {
        const TestFolder folder;
        const std::filesystem::path name = core::fromUtf8("gr\xC3\xBCn");
        const std::filesystem::path wood = folder.write("assets" / name / "wood.png", "wood");
        const std::filesystem::path script = folder.write("scripts" / name / "door opener.cpp", "code");

        AssetDatabase database;
        const AssetFolders folders = findFolders(folder, database);

        for(const std::filesystem::path& file : {wood, script})
        {
            const std::string key = folders.getKey(file);
            const std::vector<AssetFolders::Item> items = folders.findItems(AssetFolders::getParent(key), "");

            REQUIRE(items.size() == 1);
            CHECK(items[0].key == key);
            CHECK(items[0].path == file);
        }

        CHECK(folders.getKey(script) == "/Scripts/gr\xC3\xBCn/door opener.cpp");
    }

    TEST_CASE("Content Browser: a project without a scripts folder shows an empty one")
    {
        const TestFolder folder;
        folder.write("assets/wood.png", "wood");

        AssetDatabase database;
        const AssetFolders folders = findFolders(folder, database);

        REQUIRE(folders.contains(AssetFolders::k_scriptsKey));
        CHECK(folders.get(AssetFolders::k_scriptsKey).name == "Scripts");
        CHECK(folders.findItems(AssetFolders::k_scriptsKey, "").empty());
        CHECK_FALSE(std::filesystem::exists(folder.getPath() / "scripts"));
    }
} //namespace vlx::tests
