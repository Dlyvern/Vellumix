#include "scene_cells.hpp"
#include "scene_folder.hpp"
#include "test_folder.hpp"

#include "engine/cell_place.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace vlx::tests
{
    using engine::ArrangedScene;
    using engine::CellPlace;
    using engine::SceneCells;
    using engine::SceneFolder;
    using engine::SceneObject;
    using engine::SceneText;
    using engine::assets::AssetId;

    class TestScene
    {
    public:
        size_t add(const std::string& name, const math::Vec3& position, std::optional<size_t> parent = {}, const nlohmann::json& components = nlohmann::json::object())
        {
            SceneObject object;
            object.json = {{"name", name}, {"transform", {{"position", {position.x, position.y, position.z}}}}};
            object.json.update(components);
            object.parent = parent;
            object.position = position;
            object.bounds = {position - math::Vec3(1.0f), position + math::Vec3(1.0f)};
            object.saved.id = AssetId{objects.size() + 1};
            objects.push_back(std::move(object));
            return objects.size() - 1;
        }

        size_t addMesh(const std::string& name, const math::Vec3& position, std::optional<size_t> parent = {})
        {
            return add(name, position, parent, {{"staticMesh", {{"primitive", "cube"}}}});
        }

        void number()
        {
            std::map<std::optional<size_t>, std::vector<size_t>> siblings;

            for(size_t i = 0; i < objects.size(); ++i)
                siblings[objects[i].parent].push_back(i);

            for(const auto& [parent, children] : siblings)
            {
                for(size_t i = 0; i < children.size(); ++i)
                    objects[children[i]].saved.order = static_cast<double>(i);
            }
        }

        SceneText split()
        {
            number();
            std::vector<SceneObject> copy = objects;
            const SceneCells::Places places = SceneCells::findPlaces(copy);
            return SceneCells::split(copy, places, activeCamera);
        }

        std::vector<SceneObject> objects;
        std::optional<size_t> activeCamera;
    };

    static std::string readFile(const std::filesystem::path& file)
    {
        std::ifstream stream(file);
        return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    }

    static std::vector<std::string> getNames(const std::string& text)
    {
        const nlohmann::json json = nlohmann::json::parse(text);
        std::vector<std::string> names;

        for(const nlohmann::json& entity : json.at("entities"))
            names.push_back(entity.at("name").get<std::string>());

        return names;
    }

    static std::vector<std::string> getNames(const std::filesystem::path& scene)
    {
        const nlohmann::json json = SceneFolder(scene).read();
        std::vector<std::string> names;

        for(const engine::ArrangedObject& object : SceneCells::arrange(json).objects)
            names.push_back(object.json->at("name").get<std::string>());

        return names;
    }

    static void checkSame(const std::vector<SceneObject>& expected, const ArrangedScene& scene)
    {
        REQUIRE(scene.objects.size() == expected.size());

        for(size_t i = 0; i < expected.size(); ++i)
        {
            CAPTURE(i);
            nlohmann::json json = *scene.objects[i].json;
            json.erase("id");
            json.erase("parent");
            json.erase("order");

            REQUIRE(json == expected[i].json);
            REQUIRE(scene.objects[i].parent == expected[i].parent);
            REQUIRE(scene.objects[i].saved == expected[i].saved);
        }
    }

    TEST_CASE("Scene cells: the middle of the first cell is the middle of the world")
    {
        CHECK(CellPlace::find({0.0f, 0.0f, 0.0f}) == CellPlace{0, 0});
        CHECK(CellPlace::find({63.9f, 5000.0f, -63.9f}) == CellPlace{0, 0});
        CHECK(CellPlace::find({64.1f, 0.0f, -64.1f}) == CellPlace{1, -1});
        CHECK(CellPlace::find({-1280.0f, 0.0f, 300.0f}) == CellPlace{-10, 2});
        CHECK(CellPlace{-10, 2}.getName() == "-10_2");

        CHECK_FALSE(CellPlace::find({std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f}));
        CHECK_FALSE(CellPlace::find({0.0f, 0.0f, std::numeric_limits<float>::infinity()}));
        CHECK_FALSE(CellPlace::find({1.0e12f, 0.0f, 0.0f}));
    }

    TEST_CASE("Scene cells: a group is split, everything else keeps its children")
    {
        TestScene scene;
        const size_t city = scene.add("City", {0.0f, 0.0f, 0.0f});
        scene.addMesh("House", {0.0f, 0.0f, 0.0f}, city);
        const size_t car = scene.addMesh("Car", {60.0f, 0.0f, 0.0f}, city);
        scene.addMesh("Wheel", {70.0f, 0.0f, 0.0f}, car);
        const size_t village = scene.add("Village", {0.0f, 0.0f, 0.0f}, city);
        scene.addMesh("Barn", {500.0f, 0.0f, 0.0f}, village);
        scene.addMesh("Fence", {505.0f, 0.0f, 0.0f}, village);
        const size_t bus = scene.addMesh("Bus", {500.0f, 0.0f, 0.0f});
        scene.add("Driver", {500.0f, 1.0f, 0.0f}, bus, {{"camera", nlohmann::json::object()}});
        scene.add("Sun", {500.0f, 0.0f, 0.0f}, {}, {{"directionalLight", nlohmann::json::object()}});
        scene.add("Mood", {500.0f, 0.0f, 0.0f}, {}, {{"postProcessVolume", nlohmann::json::object()}});
        scene.add("Marker", {500.0f, 0.0f, 0.0f});

        const SceneText text = scene.split();
        CHECK(getNames(text.main) == std::vector<std::string>{"City", "Bus", "Driver", "Sun", "Mood"});
        REQUIRE(text.cells.size() == 2);
        CHECK(getNames(text.cells.at({0, 0}).text) == std::vector<std::string>{"House", "Car", "Wheel"});
        CHECK(getNames(text.cells.at({4, 0}).text) == std::vector<std::string>{"Village", "Barn", "Fence", "Marker"});
    }

    TEST_CASE("Scene cells: a cell knows its objects, models and bounds")
    {
        TestScene scene;
        const size_t car = scene.addMesh("Car", {60.0f, 0.0f, 0.0f});
        scene.addMesh("Wheel", {70.0f, 0.0f, 0.0f}, car);
        scene.objects[0].model = AssetId{7};
        scene.objects[1].model = AssetId{7};
        scene.objects[1].knowsBounds = false;

        const SceneText text = scene.split();
        const engine::CellText& cell = text.cells.at({0, 0});
        CHECK(cell.info.objectCount == 2);
        CHECK(cell.info.models == std::vector{AssetId{7}});
        CHECK(cell.info.bounds.min == math::Vec3(59.0f, -1.0f, -1.0f));
        CHECK(cell.info.bounds.max == math::Vec3(71.0f, 1.0f, 1.0f));
        CHECK_FALSE(cell.knowsBounds);
    }

    TEST_CASE("Scene cells: thousands of random objects come back the same and in the same order")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / u8"\u00FC\u65E5 world.vlxscene";
        std::mt19937 random(1);

        const auto pick = [&](int count) { return std::uniform_int_distribution(0, count - 1)(random); };
        const auto findPosition = [&] { return math::Vec3(std::uniform_real_distribution(-600.0f, 600.0f)(random), 0.0f, std::uniform_real_distribution(-600.0f, 600.0f)(random)); };

        for(int round = 0; round < 5; ++round)
        {
            CAPTURE(round);
            TestScene scene;
            std::vector<size_t> branch;

            for(int i = 0; i < 3000; ++i)
            {
                branch.resize(static_cast<size_t>(pick(static_cast<int>(branch.size()) + 1)));

                const std::optional<size_t> parent = branch.empty() ? std::nullopt : std::optional(branch.back());
                const std::string name = std::format("Object {}", i);
                const int kind = pick(40);

                if(kind == 0)
                    branch.push_back(scene.add(name, findPosition(), parent, {{"camera", nlohmann::json::object()}}));
                else if(kind < 15)
                    branch.push_back(scene.add(name, findPosition(), parent));
                else
                    branch.push_back(scene.addMesh(name, findPosition(), parent));

                if(kind == 0)
                    scene.activeCamera = scene.objects.size() - 1;
            }

            const SceneText text = scene.split();
            SceneFolder(file).write(text);
            CHECK(text.cells.size() > 20);

            const nlohmann::json json = SceneFolder(file).read();
            const ArrangedScene arranged = SceneCells::arrange(json);
            checkSame(scene.objects, arranged);
            CHECK(arranged.activeCamera == scene.activeCamera);
        }
    }

    TEST_CASE("Scene cells: only cells that changed are written")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "town.vlxscene";
        const std::filesystem::path cells = folder.getPath() / "town.cells";

        TestScene scene;
        const size_t town = scene.add("Town", {0.0f, 0.0f, 0.0f});
        const size_t house = scene.addMesh("House", {0.0f, 0.0f, 0.0f}, town);
        scene.addMesh("Tree", {200.0f, 0.0f, 0.0f}, town);
        scene.addMesh("Rock", {400.0f, 0.0f, 0.0f}, town);

        CHECK(SceneFolder(file).write(scene.split()) == 3);
        CHECK(SceneFolder(file).write(scene.split()) == 0);

        scene.objects[house].json["name"] = "Big house";
        CHECK(SceneFolder(file).write(scene.split()) == 1);
        CHECK(getNames(file) == std::vector<std::string>{"Town", "Big house", "Tree", "Rock"});

        scene.objects[house].position = {200.0f, 0.0f, 0.0f};
        CHECK(SceneFolder(file).write(scene.split()) == 1);
        CHECK_FALSE(std::filesystem::exists(cells / "0_0.vlxcell"));
        CHECK(getNames(file) == std::vector<std::string>{"Town", "Big house", "Tree", "Rock"});

        TestScene empty;
        empty.add("Sun", {0.0f, 0.0f, 0.0f}, {}, {{"directionalLight", nlohmann::json::object()}});
        CHECK(SceneFolder(file).write(empty.split()) == 0);
        CHECK_FALSE(std::filesystem::exists(cells));
        CHECK(getNames(file) == std::vector<std::string>{"Sun"});
    }

    TEST_CASE("Scene cells: an object between two others changes no other object")
    {
        using Orders = std::vector<std::optional<double>>;

        CHECK(SceneCells::findOrders(Orders{}).empty());
        CHECK(SceneCells::findOrders(Orders{{}, {}, {}}) == std::vector{0.0, 1.0, 2.0});
        CHECK(SceneCells::findOrders(Orders{0.0, {}, 1.0}) == std::vector{0.0, 0.5, 1.0});
        CHECK(SceneCells::findOrders(Orders{{}, 0.0, 1.0, {}}) == std::vector{-1.0, 0.0, 1.0, 2.0});
        CHECK(SceneCells::findOrders(Orders{3.0, 0.0, 1.0, 2.0}) == std::vector{-1.0, 0.0, 1.0, 2.0});
        CHECK(SceneCells::findOrders(Orders{0.0, 5.0, 1.0, 2.0}) == std::vector{0.0, 0.5, 1.0, 2.0});
        CHECK(SceneCells::findOrders(Orders{1.0, 1.0, 1.0}) == std::vector{-1.0, 0.0, 1.0});

        const double next = std::nextafter(1.0, 2.0);
        CHECK(SceneCells::findOrders(Orders{1.0, {}, next}) == std::vector{0.0, 1.0, 2.0});
    }

    static void writeTwice(const std::filesystem::path& file, const std::filesystem::path& firstCopy)
    {
        TestScene scene;
        scene.addMesh("House", {0.0f, 0.0f, 0.0f});
        scene.addMesh("Tree", {200.0f, 0.0f, 0.0f});
        SceneFolder(file).write(scene.split());
        std::filesystem::copy(file.parent_path(), firstCopy, std::filesystem::copy_options::recursive);

        scene.objects[0].json["name"] = "Hut";
        scene.objects[1].position = {400.0f, 0.0f, 0.0f};
        SceneFolder(file).write(scene.split());
    }

    TEST_CASE("Scene cells: a crash while saving leaves the scene before or after it")
    {
        const std::vector<std::string> before{"House", "Tree"};
        const std::vector<std::string> after{"Hut", "Tree"};
        const TestFolder folder;
        const std::filesystem::path newer = folder.getPath() / "newer";
        const std::filesystem::path older = folder.getPath() / "older";
        std::filesystem::create_directories(newer);
        writeTwice(newer / "town.vlxscene", older);

        const std::string mainText = readFile(newer / "town.vlxscene");
        const std::string house = readFile(newer / "town.cells" / "0_0.vlxcell");
        const std::string tree = readFile(newer / "town.cells" / "3_0.vlxcell");

        const auto open = [](const std::filesystem::path& scene)
        {
            SceneFolder(scene).finishSaving();
            CHECK_FALSE(std::filesystem::exists(scene.string() + ".new"));
            return getNames(scene);
        };

        SUBCASE("before all cells were written")
        {
            folder.write("older/town.cells/0_0.vlxcell.new", house);
            CHECK(open(older / "town.vlxscene") == before);
        }

        SUBCASE("while the main file was written")
        {
            folder.write("older/town.cells/0_0.vlxcell.new", house);
            folder.write("older/town.cells/3_0.vlxcell.new", tree);
            folder.write("older/town.vlxscene.new", mainText.substr(0, mainText.size() / 2));
            CHECK(open(older / "town.vlxscene") == before);
        }

        SUBCASE("before the first file was replaced")
        {
            folder.write("older/town.cells/0_0.vlxcell.new", house);
            folder.write("older/town.cells/3_0.vlxcell.new", tree);
            folder.write("older/town.vlxscene.new", mainText);
            CHECK(open(older / "town.vlxscene") == after);
            CHECK_FALSE(std::filesystem::exists(older / "town.cells" / "2_0.vlxcell"));
        }

        SUBCASE("between two files")
        {
            folder.write("older/town.cells/0_0.vlxcell", house);
            folder.write("older/town.cells/3_0.vlxcell.new", tree);
            folder.write("older/town.vlxscene.new", mainText);
            CHECK(open(older / "town.vlxscene") == after);
        }

        SUBCASE("and the next save does not mix in what was left")
        {
            folder.write("older/town.cells/0_0.vlxcell.new", house);

            TestScene scene;
            scene.addMesh("House", {0.0f, 0.0f, 0.0f});
            scene.addMesh("Tree", {200.0f, 0.0f, 0.0f});
            CHECK(SceneFolder(older / "town.vlxscene").write(scene.split()) == 0);
            CHECK(getNames(older / "town.vlxscene") == before);
        }
    }

    TEST_CASE("Scene cells: a missing or damaged cell is not opened as if nothing happened")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "town.vlxscene";

        TestScene scene;
        scene.addMesh("House", {0.0f, 0.0f, 0.0f});
        scene.addMesh("Tree", {200.0f, 0.0f, 0.0f});
        SceneFolder(file).write(scene.split());

        SUBCASE("missing")
        {
            std::filesystem::remove(folder.getPath() / "town.cells" / "2_0.vlxcell");
            CHECK_THROWS_WITH_AS(SceneFolder(file).read(), doctest::Contains("2_0.vlxcell"), std::exception);
        }

        SUBCASE("damaged")
        {
            folder.write("town.cells/2_0.vlxcell", "{\"formatVersion\": 2, \"entities\": [");
            CHECK_THROWS_WITH_AS(SceneFolder(file).read(), doctest::Contains("2_0.vlxcell"), std::exception);
        }

        SUBCASE("newer than the engine")
        {
            folder.write("town.cells/2_0.vlxcell", "{\"formatVersion\": 999, \"entities\": []}");
            CHECK_THROWS_WITH_AS(SceneFolder(file).read(), doctest::Contains("2_0.vlxcell"), std::exception);
        }

        SUBCASE("damaged main file")
        {
            folder.write("town.vlxscene", "{");
            CHECK_THROWS_AS(SceneFolder(file).read(), std::exception);

            CHECK_NOTHROW(SceneFolder(file).write(scene.split()));
            CHECK(getNames(file) == std::vector<std::string>{"House", "Tree"});
        }
    }

    TEST_CASE("Scene cells: cells that came from outside are loaded, objects never twice")
    {
        const TestFolder folder;
        const std::filesystem::path file = folder.getPath() / "town.vlxscene";

        TestScene scene;
        const size_t house = scene.addMesh("House", {0.0f, 0.0f, 0.0f});
        scene.addMesh("Door", {0.0f, 0.0f, 0.0f}, house);
        scene.addMesh("Tree", {200.0f, 0.0f, 0.0f});
        SceneFolder(file).write(scene.split());

        std::filesystem::copy_file(folder.getPath() / "town.cells" / "0_0.vlxcell", folder.getPath() / "town.cells" / "9_9.vlxcell");
        folder.write("town.cells/8_8.vlxcell", R"({"formatVersion": 2, "entities": [{"id": "00000000000000ff", "name": "Bush", "transform": {}, "parent": "00000000000000aa"}]})");

        std::vector<std::string> names = getNames(file);
        std::ranges::sort(names);
        CHECK(names == std::vector<std::string>{"Bush", "Door", "House", "Tree"});
    }

    TEST_CASE("Scene cells: objects inside of each other give an error")
    {
        const nlohmann::json json = nlohmann::json::parse(R"({"formatVersion": 2, "entities": [{"id": "0000000000000001", "parent": "0000000000000002"}, {"id": "0000000000000002", "parent": "0000000000000001"}]})");
        CHECK_THROWS_AS(SceneCells::arrange(json), std::exception);
    }

    TEST_CASE("Scene cells: a scene in one file still opens and is kept once")
    {
        const TestFolder folder;
        const std::string old = R"({"formatVersion": 1, "activeCamera": 1, "entities": [{"name": "Rig", "transform": {}}, {"name": "Eye", "transform": {}, "camera": {}, "parent": 0}]})";
        const std::filesystem::path file = folder.write("old.vlxscene", old);

        const nlohmann::json json = SceneFolder(file).read();
        const ArrangedScene arranged = SceneCells::arrange(json);
        REQUIRE(arranged.objects.size() == 2);
        CHECK(arranged.objects[1].parent == 0);
        CHECK_FALSE(arranged.objects[1].saved);
        CHECK(arranged.activeCamera == 1);

        TestScene scene;
        scene.addMesh("House", {0.0f, 0.0f, 0.0f});
        SceneFolder(file).write(scene.split());
        CHECK(getNames(file) == std::vector<std::string>{"House"});
        CHECK(readFile(folder.getPath() / "old.vlxscene.old") == old);

        for(const char* damaged : {R"({"formatVersion": 1, "entities": [{"parent": 0}]})", R"({"formatVersion": 1, "entities": [], "activeCamera": 0})", R"({"entities": []})"})
            CHECK_THROWS_AS(SceneCells::arrange(nlohmann::json::parse(damaged)), std::exception);
    }

    TEST_CASE("Scene cells: scenes that were renamed or copied outside of the editor do not lose objects")
    {
        const TestFolder folder;
        const std::filesystem::path main = folder.getPath() / "main.vlxscene";
        const std::filesystem::path other = folder.getPath() / "other.vlxscene";

        TestScene scene;
        scene.addMesh("House", {0.0f, 0.0f, 0.0f});
        SceneFolder(main).write(scene.split());

        TestScene changed;
        changed.addMesh("Hut", {0.0f, 0.0f, 0.0f});

        SUBCASE("only the scene file was renamed")
        {
            std::filesystem::rename(main, other);
            CHECK(getNames(other) == std::vector<std::string>{"House"});

            SceneFolder(main).write(changed.split());
            CHECK(getNames(other) == std::vector<std::string>{"House"});
            CHECK(getNames(main) == std::vector<std::string>{"Hut"});

            SceneFolder(main).write(changed.split());
            SceneFolder(other).write(scene.split());
            CHECK(std::filesystem::exists(folder.getPath() / "other.cells"));
            CHECK(getNames(other) == std::vector<std::string>{"House"});
            CHECK(getNames(main) == std::vector<std::string>{"Hut"});
        }

        SUBCASE("only the scene file was copied")
        {
            std::filesystem::copy_file(main, other);
            SceneFolder(other).write(changed.split());
            CHECK(getNames(other) == std::vector<std::string>{"Hut"});
            CHECK(getNames(main) == std::vector<std::string>{"House"});
        }

        SUBCASE("the scene file and its folder were copied")
        {
            std::filesystem::copy_file(main, other);
            std::filesystem::copy(folder.getPath() / "main.cells", folder.getPath() / "other.cells");
            SceneFolder(main).write(changed.split());
            CHECK(getNames(other) == std::vector<std::string>{"House"});

            SceneFolder(other).write(scene.split());
            CHECK_FALSE(std::filesystem::exists(folder.getPath() / "other.2.cells"));
            CHECK(getNames(other) == std::vector<std::string>{"House"});
            CHECK(getNames(main) == std::vector<std::string>{"Hut"});
        }
    }
} //namespace vlx::tests
