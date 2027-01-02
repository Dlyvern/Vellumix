#include "test_folder.hpp"
#include "test_model.hpp"
#include "test_textures.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/texture_import.hpp"
#include "engine/game_pack.hpp"
#include "engine/game_packer.hpp"
#include "engine/saved_light.hpp"
#include "engine/scene_programs.hpp"
#include "engine/script/script_materials.hpp"
#include "engine/script/script_registry.hpp"

#include "assets/imported_texture.hpp"
#include "assets/texture_cache.hpp"
#include "assets/texture_file.hpp"
#include "cell_content.hpp"
#include "far/far_cache.hpp"
#include "material_textures.hpp"
#include "model_reader.hpp"
#include "model_settings.hpp"
#include "pack/pack_file.hpp"
#include "pack/pack_model.hpp"
#include "pack/pack_names.hpp"
#include "pack/pack_program.hpp"
#include "pack/pack_texture.hpp"
#include "player_settings.hpp"
#include "probe_block.hpp"
#include "probe_cache.hpp"
#include "probe_faces.hpp"
#include "probe_file.hpp"
#include "probe_fill_result.hpp"
#include "probe_index.hpp"
#include "scene_look.hpp"

#include "vellumix/core/thread_pool.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using engine::GamePack;
    using engine::GamePacker;
    using engine::MaterialTextures;
    using engine::ModelReader;
    using engine::PackFile;
    using engine::PackModel;
    using engine::PackWriter;
    using engine::ProbeBlock;
    using engine::ProbeFile;
    using engine::SavedLight;
    using engine::SceneProgram;
    using engine::assets::AssetDatabase;
    using engine::assets::AssetId;
    using engine::assets::AssetMeta;

    static constexpr AssetId k_room{1};
    static constexpr AssetId k_lamp{2};
    static constexpr AssetId k_paint{3};
    static constexpr AssetId k_unused{4};
    static constexpr AssetId k_lost{5};
    static constexpr AssetId k_red{6};
    static constexpr AssetId k_green{7};
    static constexpr AssetId k_rough{8};

    static std::string readFile(const std::filesystem::path& path)
    {
        std::ifstream stream(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    }

    static std::string toString(const std::vector<std::byte>& bytes)
    {
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }

    class PackedProject
    {
    public:
        void add(const std::filesystem::path& asset, const AssetMeta& meta) const
        {
            REQUIRE(engine::assets::saveAssetMeta(engine::assets::getMetaPath(assets / asset), meta));
        }

        void addLamp() const
        {
            folder.write("assets/secret folder/lamp.fbx", makeModel({{"wood.tga"}, {"wood.tga"}, {"bark.dds"}}, {"Wood", "Paint", "Bark"}));
            writeTga(assets / "secret folder/wood.tga", 2, {{255, 0, 0, 255}, {255, 0, 0, 255}, {255, 0, 0, 255}, {255, 0, 0, 255}});
            writeFlatNormal(assets / "secret folder/bark.dds");

            AssetMeta meta{.id = k_lamp};
            meta.importSettings.meshes["Quad"] = {engine::DetailLevel::High, 0.5f};
            add("secret folder/lamp.fbx", meta);
        }

        void addPaint() const
        {
            engine::assets::MaterialFile paint;
            paint.roughness = 0.25f;
            paint.refraction = 2.0f;
            paint.baseColorTexture = {{}, "secret folder/wood.tga"};
            REQUIRE(engine::assets::saveMaterial(assets / "secret folder/paint.vlxmaterial", paint));
            add("secret folder/paint.vlxmaterial", {.id = k_paint});
        }

        void addBoxes(AssetId id, const std::string& name, const engine::assets::ShaderNode& node, engine::assets::SurfaceInput input) const
        {
            engine::assets::MaterialFile paint;
            paint.shader.emplace();
            paint.shader->join({{paint.shader->add(node)}, {engine::assets::ShaderGraph::k_surface, static_cast<uint32_t>(input)}});
            REQUIRE(engine::assets::saveMaterial(assets / (name + ".vlxmaterial"), paint));
            add(name + ".vlxmaterial", {.id = id});
        }

        void addBoxPaints()
        {
            using engine::assets::ShaderNodeType;
            using engine::assets::SurfaceInput;

            addLamp();
            addBoxes(k_red, "red", {.type = ShaderNodeType::Color, .color = {1.0f, 0.0f, 0.0f}}, SurfaceInput::BaseColor);
            addBoxes(k_green, "green", {.type = ShaderNodeType::Color, .color = {0.0f, 1.0f, 0.0f}}, SurfaceInput::BaseColor);
            addBoxes(k_rough, "rough", {.type = ShaderNodeType::Number, .number = 0.5f}, SurfaceInput::Roughness);
            addScene(makeLamp(k_lamp, std::format(R"({{"Wood": {{"asset": "{}"}}, "Paint": {{"asset": "{}"}}, "Bark": {{"asset": "{}"}}}})", k_red.toString(), k_green.toString(), k_rough.toString())));
        }

        void addWorld(const std::string& world = "{}")
        {
            const std::string cells = std::format(R"({{"folder": "room.cells", "list": [{{"name": "2_0", "min": [156, 0, 0], "max": [356, 50, 9], "models": ["{}"]}}, {{"name": "9_0", "min": [0, 0, 0], "max": [0, 0, 0]}}]}})", k_lamp.toString());
            const std::string lamp = std::format(R"("staticMesh": {{"asset": "{}", "mesh": "Quad", "lastPath": "secret folder/lamp.fbx"}}, "materials": {{"Wood": {{"asset": "{}"}}}})", k_lamp.toString(), k_paint.toString());
            folder.write("assets/room.cells/2_0.vlxcell", std::format(R"({{"formatVersion": 2, "entities": [{{"id": "0000000000000001", "transform": {{"position": [256, 0, 0], "scale": [200, 200, 200]}}, {}}}]}})", lamp));
            folder.write("assets/room.cells/9_0.vlxcell", R"({"formatVersion": 2, "entities": [{"id": "0000000000000003", "name": "Empty", "transform": {}}]})");
            folder.write("assets/room.vlxscene", std::format(R"({{"formatVersion": 2, "world": {}, "entities": [{{"id": "0000000000000002", "transform": {{}}, "camera": {{}}}}], "cells": {}}})", world, cells));
            add("room.vlxscene", {.id = k_room});
            REQUIRE(database.scan(assets));
        }

        void addScene(const std::string& entities)
        {
            folder.write("assets/room.vlxscene", std::format(R"({{"formatVersion": 1, "entities": [{}]}})", entities));
            add("room.vlxscene", {.id = k_room});
            REQUIRE(database.scan(assets));
        }

        static std::string makeLamp(AssetId model, std::string_view materials = "{}", std::string_view lastPath = "secret folder/lamp.fbx")
        {
            return std::format(R"({{"name": "Lamp", "transform": {{}}, "staticMesh": {{"asset": "{}", "mesh": "Quad", "lastPath": "{}"}}, "materials": {}}})", model.toString(), lastPath, materials);
        }

        GamePacker::Result pack(bool includesLight = true)
        {
            GamePacker packer(threadPool, database, {k_room, file, includesLight, folder.getPath() / "Config" / "settings.ini"});
            return packer.take();
        }

        GamePacker::Result packShaders(engine::ProgramMaker makeProgram)
        {
            GamePacker packer(threadPool, database, {.startScene = k_room, .file = file, .makeProgram = std::move(makeProgram)});
            return packer.take();
        }

        ModelReader::Result readForEditor(AssetId id)
        {
            const std::filesystem::path path = *database.findPath(id);
            ModelReader reader(threadPool, {path, id, database.getCacheDirectory(), engine::findModelMaterials(database, path, engine::readModelSettings(database, path))});
            std::optional<ModelReader::Result> result = reader.take();
            REQUIRE(result);
            return std::move(*result);
        }

        ModelReader::Result readForGame(AssetId id, const GamePack& pack)
        {
            ModelReader reader(threadPool, {.id = id, .pack = pack.getFile()});
            std::optional<ModelReader::Result> result = reader.take();
            REQUIRE(result);
            REQUIRE(result->packed);
            return std::move(*result);
        }

        TestFolder folder;
        std::filesystem::path assets{folder.getPath() / "assets"};
        std::filesystem::path file{folder.getPath() / "Builds" / "Windows" / "Game.vlxpack"};
        AssetDatabase database;
        core::ThreadPool threadPool{2};
    };

    TEST_CASE("Game pack: what was written comes back")
    {
        const TestFolder folder;
        const std::filesystem::path path = folder.getPath() / "Game.vlxpack";
        const std::string first = "first";
        const std::string second(100000, 'x');

        PackWriter writer(path);
        writer.add("one", std::as_bytes(std::span(first)));
        writer.add("two/three", std::as_bytes(std::span(second)));
        writer.add("empty", {});
        CHECK_FALSE(std::filesystem::exists(path));
        REQUIRE(writer.finish());
        CHECK(writer.getSize() == std::filesystem::file_size(path));

        const std::optional<PackFile> pack = PackFile::open(path);
        REQUIRE(pack);
        CHECK(pack->getPlaces().size() == 3);
        CHECK(toString(pack->read("one")) == first);
        CHECK(toString(pack->read("two/three")) == second);
        CHECK(pack->read("empty").empty());
        CHECK(pack->find("two/three")->size == second.size());
        CHECK_FALSE(pack->find("two"));
    }

    TEST_CASE("Game pack: a file that is no pack, was cut or is damaged is not opened")
    {
        const TestFolder folder;
        const std::filesystem::path path = folder.getPath() / "Game.vlxpack";
        const std::string content(1000, 'x');

        PackWriter writer(path);
        writer.add("content", std::as_bytes(std::span(content)));
        REQUIRE(writer.finish());

        const std::string whole = readFile(path);
        const auto opens = [&folder](const std::string& bytes)
        {
            const std::filesystem::path copy = folder.getPath() / "Copy.vlxpack";
            std::ofstream(copy, std::ios::binary) << bytes;
            return PackFile::open(copy).has_value();
        };

        CHECK(opens(whole));
        CHECK_FALSE(opens(""));
        CHECK_FALSE(opens(std::string(500, 'x')));
        CHECK_FALSE(opens(whole.substr(0, 700)));
        CHECK_FALSE(opens(whole.substr(0, whole.size() - 1)));

        std::string damaged = whole;
        damaged[damaged.find("content")] = 'k';
        CHECK_FALSE(opens(damaged));
        CHECK_FALSE(PackFile::open(folder.getPath() / "Missing.vlxpack"));
    }

    TEST_CASE("Game pack: all values of a model come back")
    {
        PackModel model;
        model.meshes.push_back({{.name = "Quad", .vertices = std::vector<engine::assets::PackedVertex>(4), .indexWords = {1, 2, 3}, .hasShortIndices = true}, {engine::DetailLevel::Low, 0.75f}});
        model.instances.push_back({.name = "Quad 1", .meshIndex = 0, .position = {1.0f, 2.0f, 3.0f}});
        model.textures.push_back({7, true, engine::assets::TextureKind::Cutout, gpu::TextureTiling::OnlyUpDown, true, true});
        model.textures.push_back({});

        engine::MaterialTextures::UsedMaterial& material = model.materials.emplace_back();
        material.data.name = "Glass";
        material.data.metallic = 0.1f;
        material.settings.alphaMode = engine::assets::AlphaMode::Translucent;
        material.settings.subsurface = 0.2f;
        material.settings.subsurfaceColor = {0.1f, 0.2f, 0.3f};
        material.settings.flutter = 0.3f;
        material.source = k_paint;
        material.orm = 1;
        material.occlusion = 0.4f;
        material.repeat = {2.0f, 3.0f};
        material.opacity = 0.5f;
        material.tint = {0.4f, 0.5f, 0.6f};
        material.refraction = 1.7f;
        material.thickness = 0.8f;
        material.decalChanges = {.color = true, .normal = false, .roughness = false, .glow = true};
        material.hasFile = true;
        material.shader = "color\nsurface 0.0";
        material.boxValues.push_back({.value = {0.7f, 0.8f, 0.9f}});
        material.boxValues.push_back({.texture = 1, .content = engine::assets::TextureContent::Normal, .smallestRepeat = 0.25f});
        material.boxValues.push_back({.texture = 0, .cutsHoles = true});

        std::vector<std::byte> bytes = model.write();
        const std::optional<PackModel> read = PackModel::read(bytes);
        REQUIRE(read);

        REQUIRE(read->meshes.size() == 1);
        CHECK(read->meshes[0].mesh.name == "Quad");
        CHECK(read->meshes[0].mesh.vertices.size() == 4);
        CHECK(read->meshes[0].mesh.indexWords == std::vector<uint32_t>{1, 2, 3});
        CHECK(read->meshes[0].settings.detail == engine::DetailLevel::Low);
        CHECK(read->meshes[0].settings.sway == 0.75f);
        REQUIRE(read->instances.size() == 1);
        CHECK(read->instances[0].position == math::Vec3(1.0f, 2.0f, 3.0f));
        CHECK(read->textures == model.textures);

        REQUIRE(read->materials.size() == 1);
        const engine::MaterialTextures::UsedMaterial& same = read->materials[0];
        CHECK(same.data.name == "Glass");
        CHECK(same.data.metallic == 0.1f);
        CHECK(same.settings.alphaMode == engine::assets::AlphaMode::Translucent);
        CHECK_FALSE(same.settings.doubleSided.has_value());
        CHECK(same.settings.subsurface == 0.2f);
        CHECK(same.settings.subsurfaceColor == material.settings.subsurfaceColor);
        CHECK(same.settings.flutter == 0.3f);
        CHECK(same.source == k_paint);
        CHECK(same.orm == 1);
        CHECK(same.occlusion == 0.4f);
        CHECK(same.repeat == material.repeat);
        CHECK(same.opacity == 0.5f);
        CHECK(same.tint == material.tint);
        CHECK(same.refraction == 1.7f);
        CHECK(same.thickness == 0.8f);
        CHECK(same.decalChanges == material.decalChanges);
        CHECK(same.hasFile);
        CHECK(same.shader == material.shader);
        REQUIRE(same.boxValues.size() == 3);
        CHECK(same.boxValues[0].value == material.boxValues[0].value);
        CHECK_FALSE(same.boxValues[0].texture.has_value());
        CHECK(same.boxValues[1].texture == 1u);
        CHECK(same.boxValues[1].content == engine::assets::TextureContent::Normal);
        CHECK(same.boxValues[1].smallestRepeat == 0.25f);
        CHECK_FALSE(same.boxValues[1].cutsHoles);
        CHECK(same.boxValues[2].cutsHoles);

        bytes[bytes.size() / 2] ^= std::byte{1};
        CHECK_FALSE(PackModel::read(bytes));
    }

    TEST_CASE("Game pack: the start scene brings what it uses, nothing else and no folder names")
    {
        PackedProject project;
        project.addLamp();
        project.addPaint();
        project.folder.write("assets/unused.fbx", makeModel({}));
        project.add("unused.fbx", {.id = k_unused});

        const std::string ownPaint = std::format(R"({{"Paint": {{"asset": "{}", "lastPath": "secret folder/paint.vlxmaterial"}}}})", k_paint.toString());
        project.addScene(PackedProject::makeLamp(k_lamp, ownPaint) + "," + PackedProject::makeLamp(k_lamp));

        const GamePacker::Result result = project.pack();
        REQUIRE(result.problem == GamePacker::Problem::None);
        CHECK(result.contents.modelCount == 1);
        CHECK(result.contents.materialCount == 4);
        CHECK(result.contents.textureCount == 2);
        CHECK(result.contents.missingCount == 0);
        CHECK_FALSE(result.contents.hasCamera);
        CHECK(result.contents.totalBytes == std::filesystem::file_size(project.file));

        const std::optional<PackFile> pack = PackFile::open(project.file);
        REQUIRE(pack);
        CHECK(pack->getPlaces().size() == 6);
        CHECK(pack->find(engine::pack::k_startScene)->size == sizeof(uint64_t));
        CHECK_FALSE(pack->find(engine::pack::getModelName(k_unused)));

        const std::string scene = toString(pack->read(engine::pack::getSceneName(k_room)));
        CHECK(scene.find(k_lamp.toString()) != std::string::npos);
        CHECK(scene.find(k_paint.toString()) != std::string::npos);

        const std::string everything = readFile(project.file);

        for(const char* text : {"secret", "lastPath", ".fbx", ".tga", ".dds", ".vlxmaterial", "DDS "})
        {
            CAPTURE(text);
            CHECK(everything.find(text) == std::string::npos);
        }

        const std::optional<PackModel> lamp = PackModel::read(pack->read(engine::pack::getModelName(k_lamp)));
        REQUIRE(lamp);
        REQUIRE(lamp->meshes.size() == 1);
        CHECK(lamp->meshes[0].settings.detail == engine::DetailLevel::High);
        CHECK(lamp->meshes[0].settings.sway == 0.5f);
        CHECK(lamp->instances.size() == 1);

        const std::optional<PackModel> paint = PackModel::read(pack->read(engine::pack::getModelName(k_paint)));
        REQUIRE(paint);
        CHECK(paint->meshes.empty());
        REQUIRE(paint->materials.size() == 1);
        CHECK(paint->materials[0].data.roughness == 0.25f);
        CHECK(paint->materials[0].refraction == 2.0f);
        CHECK(paint->materials[0].source == k_paint);

        const uint32_t wood = lamp->textures.at(lamp->materials.at(0).data.baseColorTexture).number;
        CHECK(paint->textures.at(paint->materials[0].data.baseColorTexture).number == wood);
    }

    TEST_CASE("Game pack: a decal brings its material")
    {
        PackedProject project;
        project.addLamp();
        project.addPaint();
        project.addScene(std::format(R"({{"name": "Dirt", "transform": {{}}, "decal": {{"size": [1, 1, 0.5], "material": {{"asset": "{}", "lastPath": "secret folder/paint.vlxmaterial"}}}}}})", k_paint.toString()));

        const GamePacker::Result result = project.pack();
        REQUIRE(result.problem == GamePacker::Problem::None);
        CHECK(result.contents.materialCount == 1);
        CHECK(result.contents.textureCount == 1);
        CHECK(result.contents.missingCount == 0);

        const std::optional<PackFile> pack = PackFile::open(project.file);
        REQUIRE(pack);
        CHECK(PackModel::read(pack->read(engine::pack::getModelName(k_paint))));
        CHECK(toString(pack->read(engine::pack::getSceneName(k_room))).find(k_paint.toString()) != std::string::npos);
        CHECK(readFile(project.file).find("secret") == std::string::npos);
    }

    TEST_CASE("Game pack: materials that only scripts use come along with their names")
    {
        PackedProject project;
        project.addLamp();
        project.addPaint();
        project.addScene(R"({"name": "Eye", "transform": {}, "camera": {}})");

        engine::script::ScriptRegistry scripts;
        scripts.addMaterial("Foot print", "secret folder/paint.vlxmaterial");
        scripts.addMaterial("Lost", "secret folder/lost.vlxmaterial");

        GamePacker packer(project.threadPool, project.database, {.startScene = k_room, .file = project.file, .materials = engine::script::ScriptMaterials::find(scripts, project.database)});
        const GamePacker::Result result = packer.take();
        REQUIRE(result.problem == GamePacker::Problem::None);
        CHECK(result.contents.materialCount == 1);
        CHECK(result.contents.textureCount == 1);
        CHECK(result.contents.missingCount == 1);

        const std::unique_ptr<GamePack> pack = GamePack::open(project.file);
        REQUIRE(pack);
        CHECK(pack->readScriptMaterials().get("Foot print").asset == k_paint);
        CHECK(pack->readScriptMaterials().getIds() == std::vector{k_paint});
        CHECK_FALSE(pack->readScriptMaterials().get("Lost").asset.isValid());
        CHECK(PackModel::read(pack->getFile()->read(engine::pack::getModelName(k_paint))));
        CHECK(readFile(project.file).find("secret") == std::string::npos);

        REQUIRE(project.pack().problem == GamePacker::Problem::None);
        CHECK(GamePack::open(project.file)->readScriptMaterials().getFiles().empty());
    }

    TEST_CASE("Game pack: a texture has the same bytes as in the editor")
    {
        PackedProject project;
        project.addLamp();
        project.addScene(PackedProject::makeLamp(k_lamp));
        REQUIRE(project.pack().problem == GamePacker::Problem::None);

        const std::optional<PackFile> pack = PackFile::open(project.file);
        const std::optional<PackModel> lamp = PackModel::read(pack->read(engine::pack::getModelName(k_lamp)));
        const engine::assets::TextureCache cache(project.database.getCacheDirectory(), project.database.getRoot());

        for(const auto& [name, material] : {std::pair{"wood.tga", 0}, std::pair{"bark.dds", 2}})
        {
            CAPTURE(name);
            const uint32_t number = lamp->textures.at(lamp->materials.at(material).data.baseColorTexture).number;
            const std::optional<engine::assets::TextureFile> texture = engine::findPackTexture(*pack, engine::pack::getTextureName(number));
            REQUIRE(texture);

            const engine::assets::TextureImport settings{.kind = engine::assets::TextureKind::Color};
            const auto original = engine::assets::ImportedTexture::load(cache, {project.assets / "secret folder" / name, std::nullopt}, settings, false);
            REQUIRE(original);

            const engine::FilePlace place = texture->getPlace(0);
            const std::string bytes = readFile(place.path).substr(place.offset, place.size);
            const auto unpacked = texture->unpack(0, std::as_bytes(std::span(bytes)));
            REQUIRE(unpacked);
            CHECK(unpacked->format == original->data.format);
            CHECK(unpacked->width == original->data.width);
            CHECK(unpacked->mipmaps.size() == original->data.mipmaps.size());
            CHECK(unpacked->bytes == original->data.bytes);
        }
    }

    TEST_CASE("Game pack: every cell of a scene can be read on its own")
    {
        PackedProject project;
        project.addLamp();
        project.addPaint();

        const std::string lamp = PackedProject::makeLamp(k_lamp, std::format(R"({{"Wood": {{"asset": "{}", "lastPath": "secret folder/paint.vlxmaterial"}}}})", k_paint.toString()));
        project.folder.write("assets/room.cells/2_0.vlxcell", std::format(R"({{"formatVersion": 2, "entities": [{{"id": "0000000000000001", {}]}})", lamp.substr(1)));
        project.folder.write("assets/room.cells/-1_3.vlxcell", R"({"formatVersion": 2, "entities": [{"id": "0000000000000003", "name": "Far", "transform": {}}]})");
        project.folder.write("assets/room.vlxscene", R"({"formatVersion": 2, "world": {"loadDistance": 64.0}, "entities": [{"id": "0000000000000002", "transform": {}, "camera": {}}], "cells": {"folder": "room.cells", "list": [{"name": "-1_3", "min": [0, 0, 0], "max": [0, 0, 0]}, {"name": "2_0", "min": [0, 0, 0], "max": [0, 0, 0]}]}})");
        project.add("room.vlxscene", {.id = k_room});
        REQUIRE(project.database.scan(project.assets));

        const GamePacker::Result result = project.pack();
        CHECK(result.problem == GamePacker::Problem::None);
        CHECK(result.contents.hasCamera);
        CHECK(result.contents.modelCount == 1);
        CHECK(result.contents.missingCount == 0);

        const std::unique_ptr<GamePack> pack = GamePack::open(project.file);
        REQUIRE(pack);

        const std::string scene = pack->readScene(k_room);
        CHECK(scene.find("staticMesh") == std::string::npos);
        CHECK(scene.find("camera") != std::string::npos);
        CHECK(scene.find("loadDistance") != std::string::npos);
        CHECK(scene.find("room.cells") == std::string::npos);

        const std::vector<engine::PlayedCell> cells = pack->findCells(k_room);
        REQUIRE(cells.size() == 2);
        CHECK(pack->findCells(k_lamp).empty());

        const auto lampCell = std::ranges::find(cells, engine::CellPlace{2, 0}, &engine::PlayedCell::place);
        REQUIRE(lampCell != cells.end());
        CHECK(lampCell->objects.empty());
        CHECK(lampCell->file.path == project.file);

        const std::string text = readFile(project.file).substr(lampCell->file.offset, lampCell->file.size);
        CHECK(text.find(k_lamp.toString()) != std::string::npos);
        CHECK(text.find(k_paint.toString()) != std::string::npos);
        CHECK(text.find("secret folder") == std::string::npos);

        const std::unique_ptr<engine::CellContent> content = engine::CellContent::read(std::as_bytes(std::span(text)), "2_0");
        REQUIRE(content);
        CHECK(content->objects.size() == 1);
    }

    TEST_CASE("Game pack: objects in cell files that the scene does not list are always loaded")
    {
        PackedProject project;
        project.addLamp();
        project.folder.write("assets/room.cells/2_0.vlxcell", R"({"formatVersion": 2, "entities": [{"id": "0000000000000001", "name": "Known", "transform": {}}]})");
        project.folder.write("assets/room.cells/5_5.vlxcell", R"({"formatVersion": 2, "entities": [{"id": "0000000000000004", "name": "Unknown", "transform": {}}]})");
        project.folder.write("assets/room.vlxscene", R"({"formatVersion": 2, "entities": [{"id": "0000000000000002", "transform": {}, "camera": {}}], "cells": {"folder": "room.cells", "list": [{"name": "2_0", "min": [0, 0, 0], "max": [0, 0, 0]}]}})");
        project.add("room.vlxscene", {.id = k_room});
        REQUIRE(project.database.scan(project.assets));
        REQUIRE(project.pack().problem == GamePacker::Problem::None);

        const std::unique_ptr<GamePack> pack = GamePack::open(project.file);
        REQUIRE(pack);
        CHECK(pack->readScene(k_room).find("Unknown") != std::string::npos);
        CHECK(pack->findCells(k_room).size() == 1);
    }

    TEST_CASE("Game pack: the far versions of the cells come along, with everything the game needs to show them")
    {
        PackedProject project;
        project.addLamp();
        project.addPaint();
        project.addWorld();

        const GamePacker::Result result = project.pack();
        REQUIRE(result.problem == GamePacker::Problem::None);
        CHECK(result.contents.farCellCount == 1);
        CHECK(result.contents.missingCount == 0);

        const std::unique_ptr<GamePack> pack = GamePack::open(project.file);
        REQUIRE(pack);
        CHECK(pack->findFarCells(k_lamp).empty());

        const std::vector<engine::FarCell> cells = pack->findFarCells(k_room);
        REQUIRE(cells.size() == 1);
        CHECK(cells.front().place == engine::CellPlace{2, 0});
        CHECK(cells.front().bounds.min == math::Vec3(156.0f, 0.0f, 0.0f));
        CHECK(cells.front().bounds.max == math::Vec3(356.0f, 50.0f, 9.0f));
        CHECK(cells.front().file.path == project.file);
        CHECK(cells.front().file.size == result.contents.farBytes);

        const std::vector<engine::PlayedCell> played = pack->findCells(k_room);
        REQUIRE(played.size() == 2);

        for(const engine::PlayedCell& cell : played)
        {
            REQUIRE(cell.bounds.has_value() == (cell.place == cells.front().place));

            if(!cell.bounds)
                continue;

            CHECK(cell.bounds->min == cells.front().bounds.min);
            CHECK(cell.bounds->max == cells.front().bounds.max);
        }

        const std::string bytes = readFile(project.file).substr(cells.front().file.offset, cells.front().file.size);
        const std::optional<engine::FarVersion> version = engine::FarCache::read(std::as_bytes(std::span(bytes)));
        REQUIRE(version);
        CHECK_FALSE(version->isEmpty());

        for(const engine::FarMaterial& material : version->materials)
        {
            ModelReader reader(project.threadPool, {.id = material.model, .pack = pack->getFile(), .onlyMaterials = true});
            const std::optional<ModelReader::Result> read = reader.take();
            REQUIRE(read);
            CHECK(read->model.packedMeshes.empty());
            REQUIRE(read->packed);
            CHECK(std::ranges::any_of(read->packed->materials.materials, [&](const MaterialTextures::UsedMaterial& known) { return known.data.name == material.name; }));
            CHECK(read->packed->materials.textures.size() == 2);
            CHECK((!material.file.isValid() || pack->getDatabase().findPath(material.file)));
        }

        CHECK(project.readForGame(k_lamp, *pack).model.packedMeshes.size() == 1);
        CHECK(readFile(project.file).find("secret") == std::string::npos);
    }

    TEST_CASE("Game pack: a far version is made once, not for every build")
    {
        PackedProject project;
        project.addLamp();
        project.addPaint();
        project.addWorld();
        REQUIRE(project.pack().contents.farCellCount == 1);

        const std::filesystem::path file = engine::FarCache(project.database.getCacheDirectory(), k_room).getFile({2, 0});
        const std::filesystem::file_time_type time = std::filesystem::last_write_time(file);
        CHECK(project.pack().contents.farCellCount == 1);
        CHECK(std::filesystem::last_write_time(file) == time);

        std::filesystem::resize_file(file, std::filesystem::file_size(file) - 8);
        CHECK(project.pack().contents.missingCount == 1);
        CHECK(project.pack().contents.missingCount == 0);
    }

    TEST_CASE("Game pack: a world that is loaded completely brings no far versions, also no old ones")
    {
        PackedProject project;
        project.addLamp();
        project.addPaint();
        project.addWorld();
        REQUIRE(project.pack().contents.farCellCount == 1);

        project.addWorld(R"({"loadEverything": true})");
        const GamePacker::Result result = project.pack();
        CHECK(result.problem == GamePacker::Problem::None);
        CHECK(result.contents.farCellCount == 0);
        CHECK(result.contents.missingCount == 0);

        const std::unique_ptr<GamePack> pack = GamePack::open(project.file);
        REQUIRE(pack);
        CHECK(pack->findCells(k_room).size() == 2);
        CHECK(pack->findFarCells(k_room).empty());
        CHECK_FALSE(pack->getFile()->find(engine::pack::getMaterialsName(k_lamp)));
    }

    TEST_CASE("Game pack: the game finds its start scene, its models and the settings of the project")
    {
        PackedProject project;
        project.addLamp();
        project.folder.write("Config/settings.ini", "exposure = 3");
        project.addScene(PackedProject::makeLamp(k_lamp) + R"(,{"name": "Eye", "transform": {}, "camera": {}})");
        CHECK(project.pack().contents.hasCamera);

        const std::unique_ptr<GamePack> pack = GamePack::open(project.file);
        REQUIRE(pack);
        CHECK(pack->getStartScene() == k_room);
        CHECK(pack->readScene(k_room).find(k_lamp.toString()) != std::string::npos);
        CHECK(game::openPlayerSettings("Test game", pack->readSettings(), {}).getSettings().exposure == 3.0f);

        const std::optional<std::filesystem::path> lamp = pack->getDatabase().findPath(k_lamp);
        REQUIRE(lamp);
        CHECK(pack->getDatabase().findId(*lamp) == k_lamp);
        CHECK(pack->getDatabase().getCount() == 1);

        CHECK_FALSE(GamePack::open(project.folder.getPath() / "Missing.vlxpack"));

        PackWriter writer(project.file);
        writer.add("something", {});
        REQUIRE(writer.finish());
        CHECK_FALSE(GamePack::open(project.file));
    }

    TEST_CASE("Game pack: the game learns which libraries hold its scripts, in the order of the project")
    {
        PackedProject project;
        project.addScene(R"({"name": "Eye", "transform": {}, "camera": {}})");

        for(const std::vector<std::string>& libraries : {std::vector<std::string>{"steering", "game"}, std::vector<std::string>{}})
        {
            GamePacker packer(project.threadPool, project.database, {k_room, project.file, false, {}, libraries});
            REQUIRE(packer.take().problem == GamePacker::Problem::None);

            const std::unique_ptr<GamePack> pack = GamePack::open(project.file);
            REQUIRE(pack);
            CHECK(pack->readLibraries() == libraries);
        }
    }

    TEST_CASE("Game pack: the game reads the same meshes, materials and textures as the editor")
    {
        using engine::assets::ImportedTexture;
        using engine::assets::TextureCache;

        PackedProject project;
        project.addLamp();
        writeFlatNormal(project.assets / "secret folder/bark.dds", 128, 16, 5);

        engine::assets::MaterialFile paint;
        paint.baseColorTexture = {{}, "secret folder/wood.tga"};
        paint.roughnessTexture = {{}, "secret folder/wood.tga"};
        paint.normalTexture = {{}, "secret folder/bark.dds"};
        paint.shader.emplace();
        paint.shader->join({{paint.shader->add({.type = engine::assets::ShaderNodeType::Color, .color = {0.1f, 0.5f, 0.2f}})}, {engine::assets::ShaderGraph::k_surface, static_cast<uint32_t>(engine::assets::SurfaceInput::BaseColor)}});
        REQUIRE(engine::assets::saveMaterial(project.assets / "paint.vlxmaterial", paint));
        project.add("paint.vlxmaterial", {.id = k_paint});

        const std::string ownPaint = std::format(R"({{"Paint": {{"asset": "{}"}}}})", k_paint.toString());
        project.addScene(PackedProject::makeLamp(k_lamp, ownPaint));
        REQUIRE(project.database.setTextureSettings(project.assets / "secret folder/wood.tga", {.tiling = gpu::TextureTiling::OnlyUpDown, .alwaysFullSize = true}));
        REQUIRE(project.pack().problem == GamePacker::Problem::None);

        const std::unique_ptr<GamePack> pack = GamePack::open(project.file);
        REQUIRE(pack);

        const TextureCache cache(project.database.getCacheDirectory(), project.database.getRoot());
        const TextureCache noCache({}, {});
        size_t combinedCount = 0;

        for(const AssetId id : {k_lamp, k_paint})
        {
            CAPTURE(id.toString());
            const engine::assets::ImportSettings settings = engine::readModelSettings(project.database, *project.database.findPath(id));
            const ModelReader::Result original = project.readForEditor(id);
            const ModelReader::Result packed = project.readForGame(id, *pack);

            REQUIRE(packed.model.packedMeshes.size() == original.model.packedMeshes.size());
            CHECK(packed.model.instances.size() == original.model.instances.size());

            for(size_t i = 0; i < packed.model.packedMeshes.size(); ++i)
            {
                const engine::assets::PackedMesh& mesh = packed.model.packedMeshes[i];
                CHECK(mesh.name == original.model.packedMeshes[i].name);
                CHECK(mesh.indexWords == original.model.packedMeshes[i].indexWords);
                CHECK(packed.packed->settings.getMesh(mesh.name).detail == settings.getMesh(mesh.name).detail);
                CHECK(packed.packed->settings.getMesh(mesh.name).sway == settings.getMesh(mesh.name).sway);
            }

            const MaterialTextures editor(project.database, original.model, settings, original.materials);
            const MaterialTextures game(pack->getDatabase(), packed.packed->materials);
            const auto editorImports = editor.findImports();
            const auto gameImports = game.findImports();

            REQUIRE(game.getMaterials().size() == editor.getMaterials().size());
            REQUIRE(gameImports.size() == editorImports.size());

            for(size_t i = 0; i < game.getMaterials().size(); ++i)
            {
                CHECK(game.getMaterials()[i].data.name == editor.getMaterials()[i].data.name);
                CHECK(game.getMaterials()[i].data.baseColorTexture == editor.getMaterials()[i].data.baseColorTexture);
                CHECK(game.getMaterials()[i].orm == editor.getMaterials()[i].orm);
                CHECK(game.getMaterials()[i].source == editor.getMaterials()[i].source);
                CHECK(game.getMaterials()[i].shader == editor.getMaterials()[i].shader);
                CHECK(game.getMaterials()[i].shader.empty() == (game.getMaterials()[i].source != k_paint));
                CHECK(game.getMaterials()[i].boxValues.size() == editor.getMaterials()[i].boxValues.size());
            }

            for(size_t i = 0; i < gameImports.size(); ++i)
            {
                CAPTURE(i);
                REQUIRE(gameImports[i].has_value() == editorImports[i].has_value());

                if(!gameImports[i])
                    continue;

                CHECK(gameImports[i]->kind == editorImports[i]->kind);
                CHECK(game.getTextures()[i].srgb == editor.getTextures()[i].srgb);
                CHECK(game.findTiling(i) == editor.findTiling(i));
                CHECK(game.isAlwaysFullSize(i) == editor.isAlwaysFullSize(i));
                CHECK(game.isCombined(i) == editor.isCombined(i));
                combinedCount += game.isCombined(i);

                for(const uint32_t side : {engine::assets::k_fullSize, 4u})
                {
                    CAPTURE(side);
                    engine::assets::TextureImport editorImport = *editorImports[i];
                    engine::assets::TextureImport gameImport = *gameImports[i];
                    editorImport.maximumSize = side;
                    gameImport.maximumSize = side;

                    const auto editorTexture = ImportedTexture::load(cache, editor.getSource(i), editorImport, false);
                    const auto gameTexture = ImportedTexture::load(noCache, game.getSource(i), gameImport, false);
                    REQUIRE(editorTexture);
                    REQUIRE(gameTexture);
                    CHECK(gameTexture->data.format == editorTexture->data.format);
                    CHECK(gameTexture->data.width == editorTexture->data.width);
                    CHECK(gameTexture->data.mipmaps.size() == editorTexture->data.mipmaps.size());
                    CHECK(gameTexture->data.bytes == editorTexture->data.bytes);
                }
            }
        }

        CHECK(combinedCount == 1);
    }

    TEST_CASE("Game pack: a custom shader comes back with all its values, a damaged one does not")
    {
        const SceneProgram program
        {
            .setup = "color\nsurface 0.0", .valueCount = 3, .hasSubsurface = true, .hasRoughness = true, .movesHoles = true,
            .lit = gpu::Shader({1}), .surface = gpu::Shader({2, 2}), .surfaceWithSubsurface = gpu::Shader({3}), .probeLook = gpu::Shader({4}),
            .cutOut = gpu::Shader({9}), .cutOutMotion = gpu::Shader({10}), .cutOutMask = gpu::Shader({11}),
            .translucent = gpu::Shader({5}), .translucentAsSolid = gpu::Shader({6}), .translucentMotion = gpu::Shader({7}), .decal = gpu::Shader({8})
        };

        std::vector<std::byte> bytes = engine::writePackProgram(program);
        const std::optional<SceneProgram> read = engine::readPackProgram(bytes);
        REQUIRE(read);
        CHECK(read->setup == program.setup);
        CHECK(read->valueCount == 3);
        CHECK(read->hasSubsurface);
        CHECK(read->hasRoughness);
        CHECK(read->movesHoles);
        CHECK(read->lit == program.lit);
        CHECK(read->surface == program.surface);
        CHECK(read->surfaceWithSubsurface == program.surfaceWithSubsurface);
        CHECK(read->probeLook == program.probeLook);
        CHECK(read->cutOut == program.cutOut);
        CHECK(read->cutOutMotion == program.cutOutMotion);
        CHECK(read->cutOutMask.empty());
        CHECK(read->translucent == program.translucent);
        CHECK(read->translucentAsSolid == program.translucentAsSolid);
        CHECK(read->translucentMotion == program.translucentMotion);
        CHECK(read->backgroundScatter.empty());
        CHECK(read->decal == program.decal);

        bytes[bytes.size() / 2] ^= std::byte{1};
        CHECK_FALSE(engine::readPackProgram(bytes));
    }

    TEST_CASE("Game pack: materials with the same boxes bring one shader, a broken shader does not stop the build")
    {
        PackedProject project;
        project.addBoxPaints();

        std::mutex mutex;
        std::map<std::string, std::string> asked;

        const GamePacker::Result result = project.packShaders([&](const engine::assets::MaterialPath& material, const std::string& setup)
        {
            const std::lock_guard lock(mutex);
            const std::string name = asked[setup] = material.file.stem().string();
            return name == "rough" ? std::nullopt : std::optional(SceneProgram{.setup = setup, .valueCount = 1, .lit = gpu::Shader({1, 2, 3})});
        });

        REQUIRE(result.problem == GamePacker::Problem::None);
        CHECK(asked.size() == 2);
        CHECK(result.contents.shaderCount == 1);
        CHECK(result.contents.shaderBytes > 0);
        CHECK(result.contents.brokenMaterialCount == 1);
        CHECK(result.contents.missingCount == 0);

        const std::unique_ptr<GamePack> pack = GamePack::open(project.file);
        REQUIRE(pack);
        const std::vector<SceneProgram> programs = pack->readPrograms();
        REQUIRE(programs.size() == 1);
        CHECK(programs[0].valueCount == 1);
        CHECK(programs[0].lit == gpu::Shader({1, 2, 3}));

        for(const auto& [id, hasShader] : {std::pair{k_red, true}, std::pair{k_green, true}, std::pair{k_rough, false}})
        {
            CAPTURE(id.toString());
            const std::optional<PackModel> paint = PackModel::read(pack->getFile()->read(engine::pack::getModelName(id)));
            REQUIRE(paint);
            CHECK((paint->materials.at(0).shader == programs[0].setup) == hasShader);
        }
    }

    TEST_CASE("Game pack: a child material brings its own values and shares the shader of its parent")
    {
        using engine::assets::ShaderNodeType;
        using engine::assets::SurfaceInput;

        constexpr math::Vec3 k_color{0.0f, 1.0f, 0.0f};

        PackedProject project;
        project.addLamp();
        project.addBoxes(k_red, "red", {.type = ShaderNodeType::Color, .name = "Paint color", .color = {1.0f, 0.0f, 0.0f}}, SurfaceInput::BaseColor);

        engine::assets::MaterialFile child;
        child.parent = engine::assets::MaterialParent{.file = {k_red, "red.vlxmaterial"}, .changes = {{.name = "Paint color", .value = k_color}}};
        REQUIRE(engine::assets::saveMaterial(project.assets / "green.vlxmaterial", child));
        project.add("green.vlxmaterial", {.id = k_green});
        project.addScene(PackedProject::makeLamp(k_lamp, std::format(R"({{"Wood": {{"asset": "{}"}}, "Paint": {{"asset": "{}"}}}})", k_red.toString(), k_green.toString())));

        std::mutex mutex;
        std::vector<std::string> asked;

        const GamePacker::Result result = project.packShaders([&](const engine::assets::MaterialPath&, const std::string& setup)
        {
            const std::lock_guard lock(mutex);
            asked.push_back(setup);
            return std::optional(SceneProgram{.setup = setup, .valueCount = 1, .lit = gpu::Shader({1, 2, 3})});
        });

        REQUIRE(result.problem == GamePacker::Problem::None);
        CHECK(asked.size() == 1);
        CHECK(result.contents.shaderCount == 1);
        CHECK(result.contents.brokenMaterialCount == 0);
        CHECK(result.contents.missingCount == 0);

        const std::unique_ptr<GamePack> pack = GamePack::open(project.file);
        REQUIRE(pack);

        for(const auto& [id, color] : {std::pair{k_red, math::Vec3(1.0f, 0.0f, 0.0f)}, std::pair{k_green, k_color}})
        {
            CAPTURE(id.toString());
            const std::optional<PackModel> paint = PackModel::read(pack->getFile()->read(engine::pack::getModelName(id)));
            REQUIRE(paint);

            const MaterialTextures::UsedMaterial& material = paint->materials.at(0);
            CHECK(material.shader == asked.at(0));
            REQUIRE(material.boxValues.size() == 1);
            CHECK(material.boxValues[0].value == color);
        }
    }

    TEST_CASE("Game pack: without custom shaders nothing is asked for and nothing is written")
    {
        PackedProject project;
        project.addLamp();
        project.addPaint();
        project.addScene(PackedProject::makeLamp(k_lamp));

        const GamePacker::Result result = project.packShaders([](const engine::assets::MaterialPath&, const std::string&) -> std::optional<SceneProgram>
        {
            FAIL_CHECK("no material has boxes");
            return std::nullopt;
        });

        CHECK(result.contents.shaderCount == 0);
        CHECK(result.contents.brokenMaterialCount == 0);
        CHECK_FALSE(PackFile::open(project.file)->find(engine::pack::k_shaderVersion));
        CHECK(GamePack::open(project.file)->readPrograms().empty());
    }

    TEST_CASE("Game pack: custom shaders of another version are never used, a damaged one is left out")
    {
        PackedProject project;
        project.addBoxPaints();
        project.packShaders([](const engine::assets::MaterialPath&, const std::string& setup) { return std::optional(SceneProgram{.setup = setup, .lit = gpu::Shader({1, 2, 3})}); });

        const std::optional<PackFile> original = PackFile::open(project.file);
        REQUIRE(original);

        const auto countPrograms = [&](std::string_view damaged)
        {
            const std::filesystem::path copy = project.folder.getPath() / "Copy.vlxpack";
            PackWriter writer(copy);

            for(const auto& [name, place] : original->getPlaces())
            {
                std::vector<std::byte> bytes = original->read(name);

                if(name == damaged)
                    bytes.back() ^= std::byte{1};

                writer.add(name, bytes);
            }

            REQUIRE(writer.finish());
            return GamePack::open(copy)->readPrograms().size();
        };

        CHECK(countPrograms("") == 2);
        CHECK(countPrograms(engine::pack::getShaderName(1)) == 1);
        CHECK(countPrograms(engine::pack::k_shaderVersion) == 0);
    }

    TEST_CASE("Game pack: missing files are counted and the rest still arrives")
    {
        PackedProject project;
        project.addLamp();
        std::filesystem::remove(project.assets / "secret folder/bark.dds");
        project.addScene(PackedProject::makeLamp(k_lamp) + "," + PackedProject::makeLamp(k_lost, "{}", "secret folder/lost.fbx"));

        const GamePacker::Result result = project.pack();
        CHECK(result.problem == GamePacker::Problem::None);
        CHECK(result.contents.modelCount == 1);
        CHECK(result.contents.textureCount == 1);
        CHECK(result.contents.missingCount == 2);
    }

    TEST_CASE("Game pack: a model that is only found by its last path gets its real ID in the game")
    {
        PackedProject project;
        project.addLamp();
        project.addScene(PackedProject::makeLamp(k_lost));

        const GamePacker::Result result = project.pack();
        CHECK(result.contents.modelCount == 1);
        CHECK(result.contents.missingCount == 0);

        const std::string scene = toString(PackFile::open(project.file)->read(engine::pack::getSceneName(k_room)));
        CHECK(scene.find(k_lamp.toString()) != std::string::npos);
        CHECK(scene.find(k_lost.toString()) == std::string::npos);
    }

    TEST_CASE("Game pack: a broken scene or a cancelled build leaves no file, an old file stays")
    {
        PackedProject project;
        project.addLamp();
        project.addScene(PackedProject::makeLamp(k_lamp));
        project.folder.write("Builds/Windows/Game.vlxpack", "old game");

        {
            GamePacker packer(project.threadPool, project.database, {k_room, project.file});
            packer.cancel();
            CHECK(packer.take().problem == GamePacker::Problem::Cancelled);
        }

        project.folder.write("assets/room.vlxscene", "no scene");
        CHECK(project.pack().problem == GamePacker::Problem::SceneUnreadable);
        CHECK(readFile(project.file) == "old game");

        size_t files = 0;

        for([[maybe_unused]] const auto& entry : std::filesystem::directory_iterator(project.file.parent_path()))
            ++files;

        CHECK(files == 1);
    }

    TEST_CASE("Game pack: the saved light comes along when it is wanted and fits the scene")
    {
        constexpr uint32_t k_detail = 8;
        constexpr engine::ProbeKind k_kind{.spacing = 1.5f, .detail = k_detail};
        constexpr engine::ProbeCell k_cell{0, {1, 2, 3}};
        constexpr size_t k_words = size_t(2) * engine::k_probeFacesX * engine::k_probeFacesY * k_detail * k_detail;

        const auto makeProbes = [](float spacing) { return std::format(R"({{"transform": {{}}, "lightProbes": {{"spacing": {}, "detail": 8}}}})", spacing); };

        PackedProject project;
        project.addScene("");
        CHECK(SavedLight::find(project.database, k_room).state == SavedLight::State::NoProbes);

        project.addScene(makeProbes(1.5f));
        CHECK(SavedLight::find(project.database, k_room).state == SavedLight::State::Missing);
        CHECK(project.pack().contents.lightPlaceCount == 0);

        const ProbeFile file(project.database.getCacheDirectory(), k_room);
        const ProbeBlock block = ProbeBlock::of(k_cell);
        const engine::ProbeCache::Pictures pictures{.cell = k_cell, .position = math::Vec3(1.0f), .words = std::make_shared<const std::vector<uint32_t>>(k_words, 9)};
        const std::optional<uint64_t> photoBytes = file.writePhotos(k_kind, block, std::span(&pictures, 1));
        REQUIRE(photoBytes);

        engine::ProbeIndex::Block content{.photoBytes = *photoBytes};
        content.photos.set(ProbeBlock::getIndex(k_cell));
        engine::ProbeIndex index(k_kind, {});
        index.set(block, content);
        REQUIRE(file.writeIndex(index));

        const SavedLight light = SavedLight::find(project.database, k_room);
        CHECK(light.state == SavedLight::State::Ready);
        CHECK(light.placeCount == 1);

        const GamePacker::Result result = project.pack();
        CHECK(result.contents.lightPlaceCount == 1);
        CHECK(result.contents.lightBytes > *photoBytes);

        const std::string name = file.getPhotoPath(k_kind, block).lexically_relative(file.getFolder()).generic_string();
        const auto places = ProbeFile::unpackPhotos(k_kind, block, PackFile::open(project.file)->read(engine::pack::getLightName(k_room, name)));
        REQUIRE(places);
        CHECK(places->size() == 1);

        const ProbeFile packed(GamePack::open(project.file)->getFile(), k_room);
        const std::optional<engine::ProbeIndex> packedIndex = packed.readIndex();
        REQUIRE(packedIndex);
        CHECK(packedIndex->getPhotoCount() == 1);
        CHECK(packed.getPhotoPlace(k_kind, block).path == project.file);
        CHECK(packed.getPhotoPlace(k_kind, block).size == *photoBytes);
        CHECK(packed.readPhotos(k_kind, block).size() == 1);
        CHECK(packed.readLights(k_kind, block).empty());
        CHECK_FALSE(ProbeFile(GamePack::open(project.file)->getFile(), k_lost).readIndex());

        CHECK(project.pack(false).contents.lightBytes == 0);

        project.addScene(makeProbes(2.0f));
        CHECK(SavedLight::find(project.database, k_room).state == SavedLight::State::Outdated);
        CHECK(project.pack().contents.lightBytes == 0);
    }

    TEST_CASE("Saved light: it counts as complete only after a finished fill, until places get lost or the scene changes")
    {
        using Coverage = SavedLight::Coverage;

        constexpr engine::ProbeKind k_kind{.spacing = 1.5f, .detail = 8};
        constexpr std::array k_cells{engine::ProbeCell{0, {1, 2, 3}}, engine::ProbeCell{0, {2, 2, 3}}, engine::ProbeCell{0, {40, 2, 3}}};

        const engine::SceneLook scene({{7, {math::Vec3(1.0f), math::Vec3(2.0f)}}});
        const engine::SceneLook otherScene({{8, {math::Vec3(1.0f), math::Vec3(2.0f)}}});

        PackedProject project;
        project.addScene(R"({"transform": {}, "lightProbes": {"spacing": 1.5, "detail": 8}})");

        const ProbeFile file(project.database.getCacheDirectory(), k_room);

        const auto save = [&](size_t cellCount, const engine::SceneLook& look)
        {
            engine::ProbeIndex index(k_kind, look);

            for(size_t i = 0; i < cellCount; ++i)
            {
                const ProbeBlock block = ProbeBlock::of(k_cells[i]);
                engine::ProbeIndex::Block content = index.find(block) ? *index.find(block) : engine::ProbeIndex::Block();
                content.photos.set(ProbeBlock::getIndex(k_cells[i]));
                index.set(block, content);
            }

            REQUIRE(file.writeIndex(index));
            return SavedLight::find(project.database, k_room);
        };

        CHECK(save(3, scene).coverage == Coverage::NeverFilled);

        engine::ProbeFillResult fill{.kind = k_kind, .scene = scene};
        fill.add(k_cells);
        REQUIRE(file.writeFill(fill));

        const SavedLight complete = save(3, scene);
        CHECK(complete.coverage == Coverage::Complete);
        CHECK(complete.neededCount == 3);
        CHECK(complete.missingCount == 0);

        for(const size_t cellCount : {1, 2})
        {
            const SavedLight light = save(cellCount, scene);
            CHECK(light.coverage == Coverage::PlacesMissing);
            CHECK(light.missingCount == 3 - cellCount);
        }

        CHECK(save(3, otherScene).coverage == Coverage::SceneChanged);

        fill.kind.detail = 16;
        REQUIRE(file.writeFill(fill));
        CHECK(save(3, scene).coverage == Coverage::NeverFilled);
    }
} //namespace vlx::tests
