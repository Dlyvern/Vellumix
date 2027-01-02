#include "test_fire.hpp"
#include "test_folder.hpp"

#include "material_document.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/asset_reference.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_graph.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace vlx::tests
{
    using namespace engine::assets;
    using editor::MaterialDocument;

    static constexpr math::Vec3 k_blue{0.0f, 0.0f, 1.0f};

    class FireFolder
    {
    public:
        FireFolder()
        {
            save(parent, fire);
            save(child, makeChild(fire, {AssetId{7}, "Fire.vlxmaterial"}, k_blue));
        }

        static void save(const std::filesystem::path& path, const MaterialFile& material)
        {
            REQUIRE(saveMaterial(path, material));
        }

        MaterialPath getChild() const
        {
            return {child, parent};
        }

        MaterialFile load() const
        {
            MaterialFile material;
            REQUIRE(loadMaterial(getChild(), material));
            return material;
        }

        TestFolder folder;
        std::filesystem::path parent{folder.getPath() / "Fire.vlxmaterial"};
        std::filesystem::path child{folder.getPath() / "Blue.vlxmaterial"};
        MaterialFile fire{makeFire()};
    };

    TEST_CASE("Child materials: the file only holds the parent and what was changed")
    {
        FireFolder files;
        MaterialFile child = files.load();
        child.parent->change(getBox(child, "Dissolve"), 0.75f);
        child.parent->change(getBox(child, "Bark"), AssetReference{AssetId{9}, "moss.tga"});
        files.save(files.child, child);

        std::ifstream stream(files.child);
        const nlohmann::json json = nlohmann::json::parse(stream);
        CHECK(json.size() == 3);
        CHECK(json.at("parent").at("lastPath") == "Fire.vlxmaterial");
        CHECK(json.at("changes").size() == 3);

        const MaterialFile loaded = files.load();
        CHECK(loaded.parent == child.parent);
        CHECK(loaded.parent->file == AssetReference{AssetId{7}, "Fire.vlxmaterial"});
        CHECK(loaded.roughness == 0.3f);
        CHECK(loaded.shader->getLines() == files.fire.shader->getLines());
        CHECK(getBox(loaded, "Fire color").color == k_blue);
        CHECK(getBox(loaded, "Dissolve").number == 0.75f);
        CHECK(getBox(loaded, "Bark").texture == AssetReference{AssetId{9}, "moss.tga"});
    }

    TEST_CASE("Child materials: a child follows its parent, but keeps what was changed")
    {
        FireFolder files;
        files.fire.roughness = 0.9f;
        files.fire.doubleSided = true;
        files.fire.shader->findNamed("Fire color")->color = {0.0f, 1.0f, 0.0f};
        files.fire.shader->findNamed("Dissolve")->number = 0.6f;
        files.save(files.parent, files.fire);

        const MaterialFile child = files.load();
        CHECK(child.roughness == 0.9f);
        CHECK(child.doubleSided);
        CHECK(getBox(child, "Dissolve").number == 0.6f);
        CHECK(getBox(child, "Fire color").color == k_blue);
    }

    TEST_CASE("Child materials: a box with a new name keeps the value of the child")
    {
        FireFolder files;
        const uint32_t box = getBox(files.fire, "Fire color").id;
        files.fire.shader->setName(box, "Flame");
        files.save(files.parent, files.fire);

        const MaterialFile child = files.load();
        CHECK(getBox(child, "Flame").color == k_blue);
        CHECK(child.parent->isChanged(getBox(child, "Flame")));

        SUBCASE("also when it gets another one later")
        {
            files.save(files.child, child);
            files.fire.shader->setName(box, "Heat");
            files.save(files.parent, files.fire);
            CHECK(getBox(files.load(), "Heat").color == k_blue);
        }

        SUBCASE("unless another box took the old name")
        {
            files.fire.shader->add({.type = ShaderNodeType::Color, .name = "Fire color"});
            files.save(files.parent, files.fire);

            const MaterialFile other = files.load();
            CHECK(getBox(other, "Fire color").color == k_blue);
            CHECK(getBox(other, "Flame").color == getBox(files.fire, "Flame").color);
        }
    }

    TEST_CASE("Child materials: a value without its box waits until the box is back")
    {
        FireFolder files;
        MaterialFile other = files.fire;
        const uint32_t box = getBox(other, "Fire color").id;

        SUBCASE("the box is gone")
        {
            other.shader->remove(box);
        }

        SUBCASE("the box has no name")
        {
            other.shader->setName(box, "");
        }

        SUBCASE("the box is of another kind")
        {
            other.shader->remove(box);
            other.shader->add({.type = ShaderNodeType::Number, .name = "Fire color", .number = 0.1f});
        }

        files.save(files.parent, other);
        const MaterialFile child = files.load();
        CHECK(child.shader == other.shader);
        CHECK(child.parent->changes.size() == 1);

        files.save(files.child, child);
        files.save(files.parent, files.fire);
        CHECK(getBox(files.load(), "Fire color").color == k_blue);
    }

    TEST_CASE("Child materials: without a parent a child gets a plain look and forgets nothing")
    {
        const FireFolder files;
        MaterialPath path = files.getChild();

        SUBCASE("nobody knows the parent")
        {
            path.parent.clear();
        }

        SUBCASE("the file of the parent is gone")
        {
            std::filesystem::remove(files.parent);
        }

        SUBCASE("the parent is a child itself")
        {
            files.save(files.parent, makeChild(files.fire, {{}, "Coal.vlxmaterial"}, k_blue));
        }

        MaterialFile child;
        REQUIRE(loadMaterial(path, child));
        CHECK(child.parent->changes.size() == 1);
        files.save(files.child, child);

        child.parent.reset();
        CHECK(child == MaterialFile{});

        files.save(files.parent, files.fire);
        CHECK(getBox(files.load(), "Fire color").color == k_blue);
    }

    TEST_CASE("Child materials: the project knows who belongs to whom")
    {
        const FireFolder files;
        const std::filesystem::path& root = files.folder.getPath();
        AssetDatabase database;
        REQUIRE(database.scan(root));

        files.save(files.child, makeChild(files.fire, database.makeReference(files.parent), k_blue));
        REQUIRE(database.scan(root));

        CHECK(database.isChildMaterial(files.child));
        CHECK_FALSE(database.isChildMaterial(files.parent));
        CHECK(database.getMaterialPath(files.child) == files.getChild());
        CHECK(database.getMaterialPath(files.parent) == MaterialPath(files.parent));
        CHECK(database.findChildMaterials(files.parent) == std::vector{files.child});
        CHECK(database.findChildMaterials(files.child).empty());

        SUBCASE("also after the parent was moved")
        {
            const std::filesystem::path moved = root / "shared" / "Heat.vlxmaterial";
            std::filesystem::create_directories(moved.parent_path());
            std::filesystem::rename(files.parent, moved);
            std::filesystem::rename(getMetaPath(files.parent), getMetaPath(moved));

            REQUIRE(database.scan(root));
            CHECK(database.getMaterialPath(files.child) == MaterialPath(files.child, moved));
            CHECK(database.findChildMaterials(moved) == std::vector{files.child});
        }

        SUBCASE("a parent that is gone")
        {
            std::filesystem::remove(files.parent);
            std::filesystem::remove(getMetaPath(files.parent));

            REQUIRE(database.scan(root));
            CHECK(database.isChildMaterial(files.child));
            CHECK(database.getMaterialPath(files.child) == MaterialPath(files.child));
        }

        SUBCASE("a child is no parent")
        {
            const std::filesystem::path pale = root / "Pale.vlxmaterial";
            files.save(pale, makeChild(files.fire, database.makeReference(files.child), k_blue));

            REQUIRE(database.scan(root));
            CHECK(database.isChildMaterial(pale));
            CHECK(database.getMaterialPath(pale) == MaterialPath(pale));
        }
    }

    TEST_CASE("Child materials: a value is changed, brought back and undone")
    {
        const FireFolder files;
        MaterialDocument document;
        REQUIRE(document.open(files.getChild()));
        REQUIRE(document.isChild());

        const ShaderNode dissolve = getBox(files.fire, "Dissolve");
        CHECK_FALSE(document.isChanged(dissolve.id));
        CHECK(document.isChanged(getBox(files.fire, "Fire color").id));

        document.changeValue(dissolve.id, 0.75f);
        document.endFrame(false);
        CHECK(document.hasChanges());
        CHECK(document.isChanged(dissolve.id));
        CHECK(getBox(document.getMaterial(), "Dissolve").number == 0.75f);

        SUBCASE("bringing it back leaves nothing to save")
        {
            document.resetValue(dissolve.id);
            CHECK_FALSE(document.hasChanges());
            CHECK_FALSE(document.isChanged(dissolve.id));
            CHECK(getBox(document.getMaterial(), "Dissolve").number == dissolve.number);

            document.endFrame(false);
            document.getHistory().undo();
            CHECK(document.isChanged(dissolve.id));
            CHECK(getBox(document.getMaterial(), "Dissolve").number == 0.75f);
        }

        SUBCASE("saving keeps it")
        {
            REQUIRE(document.save());
            CHECK_FALSE(document.hasChanges());
            CHECK(getBox(files.load(), "Dissolve").number == 0.75f);
        }

        SUBCASE("a value of another kind changes nothing")
        {
            document.changeValue(dissolve.id, k_blue);
            CHECK(getBox(document.getMaterial(), "Dissolve").number == 0.75f);
        }
    }

    TEST_CASE("Child materials: an open child follows its parent without losing anything")
    {
        FireFolder files;
        MaterialDocument document;
        REQUIRE(document.open(files.getChild()));

        const uint32_t dissolve = getBox(files.fire, "Dissolve").id;
        document.changeValue(dissolve, 0.75f);
        document.endFrame(false);

        files.fire.metallic = 1.0f;
        files.fire.shader->findNamed("Dissolve")->number = 0.6f;
        files.save(files.parent, files.fire);

        CHECK_FALSE(document.refresh(files.getChild()));
        CHECK(document.hasChanges());
        CHECK(document.getMaterial().metallic == 1.0f);
        CHECK(getBox(document.getMaterial(), "Dissolve").number == 0.75f);

        document.getHistory().undo();
        CHECK_FALSE(document.hasChanges());
        CHECK(document.getMaterial().metallic == 1.0f);
        CHECK(getBox(document.getMaterial(), "Dissolve").number == 0.6f);

        document.getHistory().redo();
        CHECK(getBox(document.getMaterial(), "Dissolve").number == 0.75f);
    }

    TEST_CASE("Child materials: only a child has changed values")
    {
        const FireFolder files;
        MaterialDocument document;
        REQUIRE(document.open(files.parent));

        const uint32_t box = getBox(files.fire, "Fire color").id;
        document.changeValue(box, k_blue);
        document.resetValue(box);
        CHECK_FALSE(document.isChild());
        CHECK_FALSE(document.isChanged(box));
        CHECK_FALSE(document.hasChanges());
    }
} //namespace vlx::tests
