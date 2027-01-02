#include "test_folder.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/created_files.hpp"
#include "engine/assets/file_name.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/components/own_materials.hpp"

#include "assets/material_unpacker.hpp"
#include "model_reader.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/thread_pool.hpp"

#include <doctest/doctest.h>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using namespace engine::assets;

    static MaterialFile readMaterial(const std::filesystem::path& path)
    {
        MaterialFile material;
        REQUIRE(loadMaterial(path, material));
        return material;
    }

    TEST_CASE("Materials: all values and textures of a material file come back")
    {
        const TestFolder folder;
        const std::filesystem::path path = folder.getPath() / "Leaf.vlxmaterial";

        MaterialFile saved;
        saved.surface = AlphaMode::Mask;
        saved.alphaCutoff = 0.3f;
        saved.doubleSided = true;
        saved.opacity = 0.35f;
        saved.tint = {0.2f, 0.7f, 0.4f};
        saved.refraction = 1.33f;
        saved.thickness = 0.8f;
        saved.decalChanges = {.color = false, .normal = true, .roughness = false, .glow = true};
        saved.color = {0.1f, 0.2f, 0.3f, 0.4f};
        saved.roughness = 0.7f;
        saved.metallic = 0.6f;
        saved.occlusion = 0.9f;
        saved.glow = {12.0f, 0.5f, 0.0f};
        saved.subsurface = 0.8f;
        saved.subsurfaceColor = {0.2f, 0.9f, 0.1f};
        saved.flutter = 0.35f;
        saved.repeat = {4.0f, 0.5f};
        saved.baseColorTexture = AssetReference{AssetId{1}, "leaf/color.png"};
        saved.normalTexture = AssetReference{AssetId{2}, "leaf/normal.png"};
        saved.occlusionRoughnessMetalTexture = AssetReference{AssetId{3}, "leaf/orm.png"};
        saved.occlusionTexture = AssetReference{AssetId{4}, "leaf/occlusion.png"};
        saved.roughnessTexture = AssetReference{AssetId{5}, "leaf/roughness.png"};
        saved.metallicTexture = AssetReference{AssetId{6}, "leaf/metallic.png"};
        saved.glowTexture = AssetReference{AssetId{}, "leaf/glow.png"};

        REQUIRE(saveMaterial(path, saved));
        CHECK(readMaterial(path) == saved);

        REQUIRE(saveMaterial(path, MaterialFile{}));
        CHECK(readMaterial(path) == MaterialFile{});
    }

    TEST_CASE("Materials: a material is saved although something still reads its file")
    {
        const TestFolder folder;
        const std::filesystem::path path = folder.getPath() / "Paint.vlxmaterial";
        REQUIRE(saveMaterial(path, MaterialFile{}));

        MaterialFile paint;
        paint.roughness = 0.7f;

        std::ifstream reader(path);
        REQUIRE(reader.is_open());

        std::thread end([&reader]
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            reader.close();
        });

        const bool isSaved = saveMaterial(path, paint);
        end.join();
        CHECK(isSaved);
        CHECK(readMaterial(path) == paint);
    }

    TEST_CASE("Materials: a broken material file changes nothing")
    {
        const TestFolder folder;
        MaterialFile material;
        material.roughness = 0.2f;
        const MaterialFile before = material;

        for(const char* text : {"", "no json", "{}", R"({"formatVersion": 2})", R"({"formatVersion": 1, "roughness": "rough"})", R"({"formatVersion": 1, "color": [1, 1]})", R"({"formatVersion": 1, "roughness": 0.9, "repeat": [2]})", R"({"formatVersion": 1, "roughness": 0.9,"textures": {"normal": 5}})"})
        {
            CAPTURE(text);
            CHECK_FALSE(loadMaterial(folder.write("Broken.vlxmaterial", text), material));
            CHECK(material == before);
        }

        CHECK_FALSE(loadMaterial(folder.getPath() / "Missing.vlxmaterial", material));
        CHECK(loadMaterial(folder.write("Short.vlxmaterial", R"({"formatVersion": 1, "roughness": 5})"), material));
        CHECK(material.roughness == 1.0f);
        CHECK(material.repeat == math::Vec2(1.0f));

        CHECK(loadMaterial(folder.write("Tiny.vlxmaterial", R"({"formatVersion": 1, "repeat": [-3, 5000]})"), material));
        CHECK(material.repeat == math::Vec2(k_smallestRepeat, k_largestRepeat));

        CHECK(loadMaterial(folder.write("Weak.vlxmaterial", R"({"formatVersion": 1, "refraction": 0.2, "thickness": -1})"), material));
        CHECK(material.refraction == k_weakestRefraction);
        CHECK(material.thickness == 0.0f);

        CHECK(loadMaterial(folder.write("Strong.vlxmaterial", R"({"formatVersion": 1, "refraction": 9, "thickness": 5000})"), material));
        CHECK(material.refraction == k_strongestRefraction);
        CHECK(material.thickness == k_largestThickness);
    }

    TEST_CASE("Materials: an old file with a see-through surface becomes translucent, and only then")
    {
        const TestFolder folder;

        for(const char* text : {R"({"formatVersion": 1, "surface": "solid", "transparent": true})", R"({"formatVersion": 1, "surface": "cutout", "transparent": true})"})
        {
            CAPTURE(text);
            const MaterialFile material = readMaterial(folder.write("Old.vlxmaterial", text));
            CHECK(material.surface == AlphaMode::Translucent);
            CHECK(material.opacity == MaterialData::k_usualOpacity);
            CHECK(material.tint == math::Vec3(1.0f));
            CHECK(material.refraction == MaterialData::k_usualRefraction);
            CHECK(material.thickness == 0.0f);
        }

        CHECK(readMaterial(folder.write("Old.vlxmaterial", R"({"formatVersion": 1, "surface": "cutout", "transparent": false})")).surface == AlphaMode::Mask);

        MaterialFile material = readMaterial(folder.write("Old.vlxmaterial", R"({"formatVersion": 1, "surface": "solid", "transparent": true, "opacity": 4})"));
        CHECK(material.opacity == 1.0f);

        material.surface = AlphaMode::Opaque;
        REQUIRE(saveMaterial(folder.getPath() / "Old.vlxmaterial", material));
        CHECK(readMaterial(folder.getPath() / "Old.vlxmaterial").surface == AlphaMode::Opaque);
    }

    TEST_CASE("Materials: a decal covers everything until somebody chooses another opacity")
    {
        const TestFolder folder;
        const MaterialFile decal = readMaterial(folder.write("Dirt.vlxmaterial", R"({"formatVersion": 1, "surface": "decal"})"));
        CHECK(decal.surface == AlphaMode::Decal);
        CHECK(decal.opacity == 1.0f);
        CHECK(decal.decalChanges == DecalChanges{});
        CHECK_FALSE(decal.decalChanges.glow);

        CHECK(readMaterial(folder.write("Dirt.vlxmaterial", R"({"formatVersion": 1, "surface": "decal", "opacity": 0.3})")).opacity == 0.3f);
        CHECK(readMaterial(folder.write("Glass.vlxmaterial", R"({"formatVersion": 1, "surface": "translucent"})")).opacity == MaterialData::k_usualOpacity);

        MaterialFile material;
        material.setSurface(AlphaMode::Decal);
        CHECK(material.opacity == 1.0f);
        material.setSurface(AlphaMode::Translucent);
        CHECK(material.opacity == MaterialData::k_usualOpacity);

        material.opacity = 0.6f;
        material.setSurface(AlphaMode::Decal);
        CHECK(material.surface == AlphaMode::Decal);
        CHECK(material.opacity == 0.6f);
    }

    TEST_CASE("Materials: glass starts clear until somebody chooses another roughness")
    {
        const float usual = MaterialFile{}.roughness;
        MaterialFile material;
        CHECK(usual == MaterialData::getUsualRoughness(AlphaMode::Opaque));

        material.setSurface(AlphaMode::Translucent);
        CHECK(material.roughness == 0.0f);
        material.setSurface(AlphaMode::Opaque);
        CHECK(material.roughness == usual);
        material.setSurface(AlphaMode::Decal);
        CHECK(material.roughness == usual);

        material.roughness = 0.3f;
        material.setSurface(AlphaMode::Translucent);
        CHECK(material.roughness == 0.3f);

        for(const auto texture : {&MaterialFile::roughnessTexture, &MaterialFile::occlusionRoughnessMetalTexture})
        {
            MaterialFile textured;
            textured.*texture = AssetReference{{}, "rough.png"};
            textured.setSurface(AlphaMode::Translucent);
            CHECK(textured.roughness == usual);
        }
    }

    TEST_CASE("Materials: many files read at once keep their own values and IDs")
    {
        constexpr uint64_t k_count = 64;
        constexpr uint64_t k_broken = 20;

        const TestFolder folder;
        const std::filesystem::path root = folder.getPath() / "assets";
        MaterialPaths paths;

        for(uint64_t i = 0; i < k_count; ++i)
        {
            const std::string name = "Material" + std::to_string(i);
            const std::filesystem::path path = folder.write("assets/" + name + ".vlxmaterial", "{");

            if(i != k_broken)
                REQUIRE(saveMaterial(path, {.roughness = static_cast<float>(i) / k_count}));

            REQUIRE(saveAssetMeta(getMetaPath(path), {.id = AssetId{i + 1}}));
            paths.emplace(name, path);
        }

        AssetDatabase database;
        REQUIRE(database.scan(root));
        CHECK(database.getCount() == k_count);

        const MaterialFiles files = loadMaterials(paths);
        CHECK(files.size() == k_count - 1);

        for(uint64_t i = 0; i < k_count; ++i)
        {
            const std::string name = "Material" + std::to_string(i);
            CHECK(database.findPath(AssetId{i + 1}) == paths.at(name).file);
            CHECK(files.contains(name) == (i != k_broken));

            if(i != k_broken && files.contains(name))
                CHECK(files.at(name).roughness == static_cast<float>(i) / k_count);
        }
    }

    TEST_CASE("Materials: a material name becomes a name for a file")
    {
        const std::vector<std::pair<std::string, std::string>> names
        {
            {"Brick", "Brick"},
            {"Brick#2", "Brick#2"},
            {"walls/red\\old", "walls_red_old"},
            {"a:b*c?d\"e<f>g|h\ti", "a_b_c_d_e_f_g_h_i"},
            {"  Leaf. . ", "Leaf"},
            {"..", ""},
            {"", ""},
            {"Aux", "_Aux"},
            {"com1.old", "_com1.old"},
            {"com", "com"},
            {"Conrete", "Conrete"},
            {"M\xC3\xBC" "ll", "M\xC3\xBC" "ll"}
        };

        for(const auto& [name, expected] : names)
        {
            CAPTURE(name);
            CHECK(toFileName(name) == expected);
        }
    }

    TEST_CASE("Materials: the folder for materials stays inside the project")
    {
        const std::filesystem::path root = "C:/game/assets";
        const std::filesystem::path model = root / "props/lamp";

        CHECK(findMaterialFolder(root, model, "Materials") == model / "Materials");
        CHECK(findMaterialFolder(root, model, "old/Materials/") == model / "old/Materials");
        CHECK(findMaterialFolder(root, model, "") == model);
        CHECK(findMaterialFolder(root, model, "  Materials ") == model / "Materials");
        CHECK(findMaterialFolder(root, model, "  ") == model);
        CHECK(findMaterialFolder(root, model, "/Materials") == root / "Materials");
        CHECK(findMaterialFolder(root, model, "\\Shared\\Materials") == root / "Shared/Materials");

        for(const char* text : {"..", "../Materials", "/../Materials", "a/../../b", "C:/Materials", "a?", "Materials /b", "aux"})
        {
            CAPTURE(text);
            CHECK_FALSE(findMaterialFolder(root, model, text));
        }
    }

    TEST_CASE("Materials: models in one folder do not share their materials by accident")
    {
        const TestFolder folder;
        const std::filesystem::path chair = folder.write("props/Chair.fbx", "model");
        const std::filesystem::path table = folder.write("props/Table .fbx", "model");
        CHECK(suggestMaterialFolder(chair, {}) == "Materials");

        folder.write("props/Materials/Wood.vlxmaterial", "{}");
        CHECK(suggestMaterialFolder(chair, {}) == "Materials/Chair");
        CHECK(suggestMaterialFolder(table, {}) == "Materials/Table");

        ImportSettings settings;
        settings.materials["Wood"].flutter = 0.5f;
        CHECK(suggestMaterialFolder(chair, settings) == "Materials/Chair");

        settings.materials["Wood"].file = AssetReference{AssetId{1}, "props/Materials/Wood.vlxmaterial"};
        CHECK(suggestMaterialFolder(chair, settings) == "Materials");
    }

    TEST_CASE("Materials: an unpacked material has the values of the model and of its settings")
    {
        const TestFolder folder;
        const std::filesystem::path root = folder.getPath() / "assets";
        const std::filesystem::path model = folder.write("assets/tree/tree.fbx", "model");
        const std::filesystem::path color = folder.write("assets/tree/textures/leaf.png", "color");
        const std::filesystem::path specular = folder.write("assets/tree/textures/leaf_orm.dds", "specular");
        const std::filesystem::path outside = folder.write("downloads/normal.png", "normal");
        const std::vector<TextureRef> textures{{color}, {specular}, {outside}, {"D:/art/lost.png"}};

        MaterialData leaf;
        leaf.name = "Leaf";
        leaf.transparent = true;
        leaf.alphaCutoff = 0.4f;
        leaf.baseColor = {0.5f, 0.6f, 0.7f, 0.8f};
        leaf.emissive = {1.0f, 2.0f, 3.0f};
        leaf.metallic = 0.3f;
        leaf.roughness = 0.2f;
        leaf.baseColorTexture = 0;
        leaf.specularTexture = 1;
        leaf.normalTexture = 2;
        leaf.emissiveTexture = 3;

        ImportSettings settings;
        settings.materials["Leaf"] = {.compressTextures = false, .subsurface = 0.6f, .subsurfaceColor = {0.1f, 0.9f, 0.2f}, .flutter = 0.7f};

        CreatedFiles created;
        const auto unpack = [&](AlphaMode surface)
        {
            const std::optional<AssetReference> file = MaterialUnpacker(root, model, model.parent_path() / "Materials", settings, created).unpack(leaf, surface, textures);
            REQUIRE(file);
            CHECK(file->asset.isValid());
            CHECK(file->lastPath == "tree/Materials/Leaf.vlxmaterial");
            return readMaterial(root / file->lastPath);
        };

        SUBCASE("a packed specular texture replaces roughness and metal")
        {
            const MaterialFile file = unpack(AlphaMode::Mask);
            CHECK(file.surface == AlphaMode::Mask);
            CHECK(file.doubleSided);
            CHECK(file.opacity == 0.8f);
            CHECK(file.alphaCutoff == 0.4f);
            CHECK(file.color == leaf.baseColor);
            CHECK(file.glow == leaf.emissive);
            CHECK(file.metallic == 1.0f);
            CHECK(file.roughness == 1.0f);
            CHECK(file.occlusion == 0.0f);
            CHECK(file.subsurface == 0.6f);
            CHECK(file.subsurfaceColor == math::Vec3(0.1f, 0.9f, 0.2f));
            CHECK(file.flutter == 0.7f);

            AssetMeta colorMeta;
            REQUIRE(loadAssetMeta(getMetaPath(color), colorMeta));
            CHECK(file.baseColorTexture == AssetReference{colorMeta.id, "tree/textures/leaf.png"});
            CHECK(colorMeta.textureSettings.compressed == false);

            AssetMeta specularMeta;
            REQUIRE(loadAssetMeta(getMetaPath(specular), specularMeta));
            CHECK(file.occlusionRoughnessMetalTexture == AssetReference{specularMeta.id, "tree/textures/leaf_orm.dds"});
            CHECK_FALSE(specularMeta.textureSettings.compressed.has_value());

            REQUIRE(file.normalTexture);
            CHECK_FALSE(file.normalTexture->asset.isValid());
            CHECK(std::filesystem::equivalent(core::fromUtf8(file.normalTexture->lastPath), outside));
            CHECK_FALSE(std::filesystem::exists(getMetaPath(outside)));
            CHECK(file.glowTexture == AssetReference{AssetId{}, "tree/textures/lost.png"});
        }

        SUBCASE("a surface to look through shows both of its sides")
        {
            leaf.baseColor.a = 1.0f;

            const MaterialFile file = unpack(leaf.getSurface());
            CHECK(file.surface == AlphaMode::Translucent);
            CHECK(file.doubleSided);
            CHECK(file.opacity == MaterialData::k_usualOpacity);
            CHECK(file.tint == math::Vec3(1.0f));
        }

        SUBCASE("the settings win over what the model says")
        {
            settings.specularPacking = SpecularPacking::Ordinary;
            settings.materials["Leaf"].alphaMode = AlphaMode::Opaque;
            settings.materials["Leaf"].doubleSided = true;

            const MaterialFile file = unpack(AlphaMode::Mask);
            CHECK(file.surface == AlphaMode::Opaque);
            CHECK(file.doubleSided);
            CHECK(file.metallic == 0.3f);
            CHECK(file.roughness == 0.2f);
            CHECK_FALSE(file.occlusionRoughnessMetalTexture);
        }

        SUBCASE("one texture for occlusion, roughness and metal")
        {
            leaf.occlusionTexture = leaf.roughnessTexture = leaf.metallicTexture = 1;

            const MaterialFile file = unpack(AlphaMode::Opaque);
            CHECK_FALSE(file.doubleSided);
            CHECK(file.occlusion == 1.0f);
            CHECK(file.metallic == 1.0f);
            REQUIRE(file.occlusionRoughnessMetalTexture);
            CHECK(file.occlusionRoughnessMetalTexture->lastPath == "tree/textures/leaf_orm.dds");
            CHECK_FALSE(file.occlusionTexture);
            CHECK_FALSE(file.roughnessTexture);
            CHECK_FALSE(file.metallicTexture);
        }

        SUBCASE("separate textures for roughness, metal and occlusion")
        {
            leaf.roughnessTexture = 1;
            leaf.metallicTexture = 3;
            leaf.occlusionTexture = 0;

            const MaterialFile file = unpack(AlphaMode::Opaque);
            CHECK(file.metallic == 0.3f);
            CHECK(file.roughness == 0.2f);
            CHECK(file.occlusion == 1.0f);
            CHECK_FALSE(file.occlusionRoughnessMetalTexture);
            REQUIRE(file.roughnessTexture);
            REQUIRE(file.metallicTexture);
            REQUIRE(file.occlusionTexture);
            CHECK(file.roughnessTexture->lastPath == "tree/textures/leaf_orm.dds");
            CHECK(file.metallicTexture->lastPath == "tree/textures/lost.png");
            CHECK(file.occlusionTexture->lastPath == "tree/textures/leaf.png");
        }

        SUBCASE("a separate occlusion texture beside one for roughness and metal")
        {
            leaf.roughnessTexture = leaf.metallicTexture = 1;
            leaf.occlusionTexture = 0;

            const MaterialFile file = unpack(AlphaMode::Opaque);
            CHECK(file.occlusion == 1.0f);
            CHECK(file.metallic == 1.0f);
            REQUIRE(file.occlusionTexture);
            CHECK(file.occlusionTexture->lastPath == "tree/textures/leaf.png");
            CHECK(file.occlusionRoughnessMetalTexture);
            CHECK_FALSE(file.roughnessTexture);
            CHECK_FALSE(file.metallicTexture);
        }

        SUBCASE("a texture keeps its own choice and its ID")
        {
            AssetMeta meta;
            meta.id = AssetId{7};
            meta.textureSettings.compressed = true;
            REQUIRE(saveAssetMeta(getMetaPath(color), meta));

            CHECK(unpack(AlphaMode::Opaque).baseColorTexture == AssetReference{AssetId{7}, "tree/textures/leaf.png"});
            REQUIRE(loadAssetMeta(getMetaPath(color), meta));
            CHECK(meta.textureSettings.compressed == true);
        }
    }

    TEST_CASE("Materials: an existing material file is used and never overwritten")
    {
        const TestFolder folder;
        const std::filesystem::path root = folder.getPath() / "assets";
        const std::filesystem::path model = folder.write("assets/lamp.fbx", "model");
        const std::filesystem::path brick = folder.write("assets/Materials/Brick.vlxmaterial", R"({"formatVersion": 1, "roughness": 0.25})");
        const std::filesystem::path wood = folder.write("assets/Materials/a_b.vlxmaterial", R"({"formatVersion": 1, "roughness": 0.75})");

        const ImportSettings settings;
        CreatedFiles created;
        MaterialUnpacker unpacker(root, model, root / "Materials", settings, created);
        unpacker.skip(wood);

        const auto unpack = [&unpacker](const char* name)
        {
            MaterialData material;
            material.name = name;
            const std::optional<AssetReference> file = unpacker.unpack(material, AlphaMode::Opaque, {});
            REQUIRE(file);
            return *file;
        };

        const AssetReference first = unpack("Brick");
        CHECK(first.lastPath == "Materials/Brick.vlxmaterial");
        CHECK(readMaterial(brick).roughness == 0.25f);

        CHECK(unpack("a/b").lastPath == "Materials/a_b 2.vlxmaterial");
        CHECK(unpack("A:B").lastPath == "Materials/A_B 3.vlxmaterial");
        CHECK(unpack("").lastPath == "Materials/Material.vlxmaterial");
        CHECK(readMaterial(wood).roughness == 0.75f);

        AssetDatabase database;
        REQUIRE(database.scan(root));
        CHECK(database.findPath(first) == brick);

        created.remove();
        CHECK(std::filesystem::exists(brick));
        CHECK(std::filesystem::exists(wood));
        CHECK_FALSE(std::filesystem::exists(root / "Materials/a_b 2.vlxmaterial"));
        CHECK_FALSE(std::filesystem::exists(getMetaPath(root / "Materials/a_b 2.vlxmaterial")));
        CHECK_FALSE(std::filesystem::exists(root / "Materials/Material.vlxmaterial"));
    }

    TEST_CASE("Materials: a reference finds its file after a move and after a lost ID")
    {
        const TestFolder folder;
        const std::filesystem::path root = folder.getPath() / "assets";
        const std::filesystem::path brick = folder.write("assets/Brick.vlxmaterial", R"({"formatVersion": 1})");
        const std::filesystem::path wood = folder.write("assets/wood.png", "wood");
        const std::filesystem::path moved = root / "shared/Brick.vlxmaterial";

        AssetDatabase database;
        REQUIRE(database.scan(root));
        REQUIRE(database.findId(brick));

        const AssetReference reference{*database.findId(brick), "Brick.vlxmaterial"};
        CHECK(database.findPath(reference) == brick);
        CHECK(database.findPath(AssetReference{AssetId{5}, "Brick.vlxmaterial"}) == brick);
        CHECK(database.findPath(AssetReference{AssetId{}, "WOOD.png"}) == wood);
        CHECK(database.findPath(AssetReference{AssetId{}, core::toUtf8(folder.getPath() / "outside.png")}) == (folder.getPath() / "outside.png").lexically_normal());
        CHECK_FALSE(database.findPath(AssetReference{AssetId{5}, "Lost.vlxmaterial"}));
        CHECK_FALSE(database.findPath(AssetReference{}));
        CHECK(database.makeReference(brick) == reference);

        std::filesystem::create_directories(moved.parent_path());
        std::filesystem::rename(brick, moved);
        std::filesystem::rename(getMetaPath(brick), getMetaPath(moved));

        REQUIRE(database.scan(root));
        CHECK(database.findPath(reference) == moved);
        CHECK(database.makeReference(moved) == AssetReference{reference.asset, "shared/Brick.vlxmaterial"});
        CHECK_FALSE(database.makeReference(brick).asset.isValid());
    }

    TEST_CASE("Materials: a new material gets a free name that works as a file")
    {
        const TestFolder folder;
        const std::filesystem::path& root = folder.getPath();
        CHECK(suggestMaterialName(root) == "New Material");

        folder.write("New Material.vlxmaterial", "{}");
        CHECK(suggestMaterialName(root) == "New Material 2");

        folder.write("New Material 2.vlxmaterial", "{}");
        CHECK(suggestMaterialName(root) == "New Material 3");
        CHECK(suggestMaterialName(root / "other") == "New Material");

        CHECK(suggestMaterialName(root, "Fire_Child") == "Fire_Child");
        folder.write("Fire_Child.vlxmaterial", "{}");
        CHECK(suggestMaterialName(root, "Fire_Child") == "Fire_Child 2");

        CHECK(makeMaterialPath(root, "Wood") == root / "Wood.vlxmaterial");
        CHECK(makeMaterialPath(root, "  Old wood ") == root / "Old wood.vlxmaterial");
        CHECK(makeMaterialPath(root, "Wood.vlxmaterial") == root / "Wood.vlxmaterial");

        for(const char* name : {"", "  ", ".vlxmaterial", "a/b", "..", "Wood?", "aux", "Wood."})
        {
            CAPTURE(name);
            CHECK_FALSE(makeMaterialPath(root, name));
        }
    }

    TEST_CASE("Materials: a material file can be read without a model")
    {
        const TestFolder folder;
        const std::filesystem::path wood = folder.getPath() / "Wood.vlxmaterial";
        const std::filesystem::path broken = folder.write("Broken.vlxmaterial", "{");

        MaterialFile saved;
        saved.roughness = 0.25f;
        REQUIRE(saveMaterial(wood, saved));

        core::ThreadPool threadPool(2);
        const std::optional<engine::ModelReader::Result> read = engine::ModelReader(threadPool, {wood, AssetId{1}, folder.getPath() / "cache", {{"Wood", wood}}}).take();

        REQUIRE(read);
        REQUIRE(read->model.materialsData.size() == 1);
        CHECK(read->model.materialsData.front().name == "Wood");
        CHECK(read->model.packedMeshes.empty());
        CHECK(read->materials.at("Wood") == saved);
        CHECK_FALSE(read->cacheKey);

        CHECK_FALSE(engine::ModelReader(threadPool, {broken, AssetId{2}, folder.getPath() / "cache", {{"Broken", broken}}}).take());
        CHECK_FALSE(engine::ModelReader(threadPool, {wood, AssetId{1}, folder.getPath() / "cache", {}}).take());
    }

    TEST_CASE("Materials: an object remembers its own materials by the names in the model")
    {
        const AssetReference oak{AssetId{1}, "Oak.vlxmaterial"};
        const AssetReference steel{AssetId{2}, "Steel.vlxmaterial"};

        engine::components::OwnMaterials materials;
        CHECK(materials.isEmpty());
        CHECK(materials.find("Wood") == nullptr);

        materials.set("Wood", steel);
        materials.set("Metal", steel);
        materials.set("Wood", oak);
        REQUIRE(materials.find("Wood"));
        REQUIRE(materials.find("Metal"));
        CHECK(*materials.find("Wood") == oak);
        CHECK(*materials.find("Metal") == steel);
        CHECK(materials.getFiles().size() == 2);

        engine::components::OwnMaterials same;
        same.set("Metal", steel);
        same.set("Wood", oak);
        CHECK(same == materials);

        same.reset("Wood");
        same.reset("Lost");
        CHECK(same != materials);
        CHECK(same.find("Wood") == nullptr);
        CHECK(materials.find("Wood") != nullptr);

        same.reset("Metal");
        CHECK(same.isEmpty());
    }
} //namespace vlx::tests
