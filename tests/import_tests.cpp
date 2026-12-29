#include "test_folder.hpp"

#include "tools/base64.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/model_importer.hpp"

#include "assets/texture_finder.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/core/thread_pool.hpp"

#include <doctest/doctest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using engine::ModelImporter;
    using engine::assets::AssetDatabase;
    using engine::assets::AssetMeta;
    using engine::assets::TextureFinder;

    struct TestTexture
    {
        std::string path;
        std::string embedded;
    };

    static std::string makeModel(const std::vector<TestTexture>& textures, const std::vector<std::string>& materials = {})
    {
        constexpr int k_firstMaterial = 300;
        constexpr int k_firstTexture = 1000;
        constexpr int k_firstVideo = 2000;

        std::string objects;
        std::string connections;

        for(size_t i = 0; i < materials.size(); ++i)
        {
            objects += std::format("Material: {}, \"Material::{}\", \"\" {{\n Version: 102\n ShadingModel: \"phong\"\n}}\n", k_firstMaterial + i, materials[i]);
            connections += std::format("C: \"OO\",{},200\nC: \"OP\",{},{},\"DiffuseColor\"\n", k_firstMaterial + i, k_firstTexture + i, k_firstMaterial + i);
        }

        for(size_t i = 0; i < textures.size(); ++i)
        {
            const TestTexture& texture = textures[i];
            const size_t textureId = k_firstTexture + i;
            const size_t videoId = k_firstVideo + i;
            const std::string files = std::format("FileName: \"{0}\"\n RelativeFilename: \"{0}\"\n", texture.path);

            objects += std::format("Texture: {}, \"Texture::Test\", \"\" {{\n Type: \"TextureVideoClip\"\n {}}}\n", textureId, files);

            if(texture.embedded.empty())
                continue;

            const auto* bytes = reinterpret_cast<const uint8_t*>(texture.embedded.data());
            const std::string content = editor::tools::encodeBase64({bytes, texture.embedded.size()});

            objects += std::format("Video: {}, \"Video::Test\", \"Clip\" {{\n Type: \"Clip\"\n {} Content: ,\n \"{}\"\n}}\n", videoId, files, content);
            connections += std::format("C: \"OO\",{},{}\n", videoId, textureId);
        }

        return std::format(R"(; FBX 7.4.0 project file
FBXHeaderExtension:  {{
 FBXVersion: 7400
}}
Objects:  {{
Geometry: 100, "Geometry::Quad", "Mesh" {{
 Vertices: *12 {{
  a: 0,0,0,1,0,0,1,1,0,0,1,0
 }}
 PolygonVertexIndex: *4 {{
  a: 0,1,2,-4
 }}
}}
Model: 200, "Model::Quad", "Mesh" {{
 Version: 232
}}
{}}}
Connections:  {{
C: "OO",200,0
C: "OO",100,200
{}}}
)", objects, connections);
    }

    static std::string read(const std::filesystem::path& path)
    {
        std::ifstream stream(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    }

    static size_t countFiles(const std::filesystem::path& folder)
    {
        size_t count = 0;

        for(const auto& entry : std::filesystem::recursive_directory_iterator(folder))
            count += entry.exists();

        return count;
    }

    static ModelImporter::State finishStep(ModelImporter& importer)
    {
        const ModelImporter::State before = importer.getState();

        while(importer.getState() == before)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            importer.update();
        }

        return importer.getState();
    }

    static std::vector<std::filesystem::path> readTexturePaths(const std::filesystem::path& model)
    {
        engine::assets::ModelData data;
        REQUIRE(engine::assets::loadModel(model, data));

        std::vector<std::filesystem::path> paths;

        for(const engine::assets::TextureRef& texture : data.texturesData)
            paths.push_back(texture.path);

        return paths;
    }

    static AssetMeta readMeta(const std::filesystem::path& model)
    {
        AssetMeta meta;
        REQUIRE(engine::assets::loadAssetMeta(engine::assets::getMetaPath(model), meta));
        return meta;
    }

    TEST_CASE("Import: a model uses the textures beside it before the original ones")
    {
        const TestFolder folder;
        const std::filesystem::path original = folder.write("original/wood.png", "original");
        const std::filesystem::path model = folder.write("project/lamp.fbx", makeModel({{core::toUtf8(original)}}));

        CHECK(std::filesystem::equivalent(readTexturePaths(model).at(0), original));

        const std::filesystem::path copy = folder.write("project/textures/wood.png", "copy");
        CHECK(std::filesystem::equivalent(readTexturePaths(model).at(0), copy));
    }

    TEST_CASE("Import: textures with the same file name stay apart")
    {
        const std::vector<std::string> originalPaths
        {
            R"(C:\art\wood\color.png)",
            "C:/art/stone/color.png",
            R"(..\..\other\stone\Color.png)",
            "stone/color.png",
            R"(C:\art\bark.png)"
        };

        const std::vector<std::filesystem::path> names = TextureFinder::chooseNames(originalPaths);
        REQUIRE(names.size() == originalPaths.size());
        CHECK(names.back() == "bark.png");

        const TestFolder folder;

        for(size_t i = 0; i < names.size(); ++i)
            folder.write("textures" / names[i], originalPaths[i]);

        const TextureFinder finder(folder.getPath() / "lamp.fbx");

        for(const std::string& originalPath : originalPaths)
        {
            CAPTURE(originalPath);
            CHECK(read(finder.find(originalPath)) == originalPath);
        }

        CHECK(finder.find("missing.png").empty());
    }

    TEST_CASE("Import: a texture with foreign letters in its name loads")
    {
        constexpr size_t k_headerSize = 128;
        constexpr size_t k_blockSize = 8;

        std::string texture(k_headerSize + k_blockSize, '\0');
        texture.replace(0, 5, "DDS \x7C");
        texture[12] = 4;
        texture[16] = 4;
        texture[76] = 32;
        texture[80] = 4;
        texture.replace(84, 4, "DXT1");

        const TestFolder folder;
        engine::assets::TextureData loaded;

        const std::filesystem::path good = folder.write(u8"\u00FC \u041F \u65E5 \U0001F600.dds", texture);
        CHECK(engine::assets::loadTexture(good, loaded));
        CHECK(loaded.width == 4);
        CHECK(engine::assets::loadSmallTexture(good, 4, loaded));

        for(const char8_t* broken : {u8"\u65E5 broken.dds", u8"\u65E5 broken.png", u8"unknown.\u65E5"})
            CHECK_FALSE(engine::assets::loadTexture(folder.write(broken, "broken"), loaded));
    }

    TEST_CASE("Import: only models that are new in the project need an import")
    {
        const TestFolder folder;
        const std::filesystem::path lamp = folder.write("assets/lamp.fbx", makeModel({}));
        const std::filesystem::path chair = folder.write("assets/chair.fbx", makeModel({}));
        const std::filesystem::path scene = folder.write("assets/room.vlxscene", "{}");
        folder.write("assets/chair.fbx.vlxmeta", R"({"formatVersion": 1, "id": "0000000000000001"})");

        AssetDatabase database;

        for(int scan = 0; scan < 2; ++scan)
        {
            REQUIRE(database.scan(folder.getPath() / "assets"));
            REQUIRE(database.getCount() == 3);
            CHECK(readMeta(lamp).needsImport);
            CHECK_FALSE(readMeta(chair).needsImport);
            CHECK_FALSE(readMeta(scene).needsImport);
        }
    }

    TEST_CASE("Import: a model from outside gets its own folder with its textures")
    {
        const TestFolder folder;
        const std::filesystem::path source = folder.write("downloads/lamp.fbx", makeModel({{"maps/wood.png"}, {"D:/art/metal.png", "embedded"}, {"D:/art/lost.png"}}));
        folder.write("downloads/maps/wood.png", "beside");
        folder.write("assets/room.vlxscene", "{}");

        AssetDatabase database;
        REQUIRE(database.scan(folder.getPath() / "assets"));
        core::ThreadPool threadPool(2);

        for(const char* name : {"lamp", "lamp 2"})
        {
            CAPTURE(name);
            const size_t filesBefore = countFiles(folder.getPath() / "assets");

            ModelImporter importer(threadPool, database, source);
            REQUIRE(finishStep(importer) == ModelImporter::State::Ready);
            CHECK_FALSE(importer.isInProject());
            CHECK(importer.getImport().meshes.size() == 1);
            CHECK(importer.getImport().triangleCount == 2);
            CHECK(importer.getImport().missingTextures == std::vector<std::string>{"D:/art/lost.png"});
            CHECK(countFiles(folder.getPath() / "assets") == filesBefore);

            importer.copyInto(folder.getPath() / "assets/props");
            REQUIRE(finishStep(importer) == ModelImporter::State::Finished);

            const std::filesystem::path model = importer.getModelPath();
            CHECK(model == folder.getPath() / "assets/props" / name / "lamp.fbx");
            CHECK(read(model) == read(source));
            CHECK(readMeta(model).needsImport);

            const std::vector<std::filesystem::path> textures = readTexturePaths(model);
            CHECK(textures.at(0) == model.parent_path() / "textures/wood.png");
            CHECK(textures.at(1) == model.parent_path() / "textures/metal.png");
            CHECK(read(textures.at(0)) == "beside");
            CHECK(read(textures.at(1)) == "embedded");
        }

        CHECK(countFiles(folder.getPath() / "downloads") == 3);
    }

    TEST_CASE("Import: a cancelled or failed import leaves nothing in the project")
    {
        const TestFolder folder;
        const std::filesystem::path source = folder.write("downloads/lamp.fbx", makeModel({{"wood.png"}, {"D:/art/metal.png", "embedded"}}, {"Wood", "Metal"}));
        const std::filesystem::path texture = folder.write("downloads/wood.png", "beside");
        folder.write("assets/room.vlxscene", "{}");

        AssetDatabase database;
        REQUIRE(database.scan(folder.getPath() / "assets"));
        core::ThreadPool threadPool(2);

        const size_t filesBefore = countFiles(folder.getPath() / "assets");

        SUBCASE("cancelled while reading")
        {
            const ModelImporter importer(threadPool, database, source);
        }

        SUBCASE("cancelled while copying")
        {
            ModelImporter importer(threadPool, database, source);
            REQUIRE(finishStep(importer) == ModelImporter::State::Ready);
            importer.copyInto(folder.getPath() / "assets/props");
        }

        SUBCASE("cancelled after the last file")
        {
            ModelImporter importer(threadPool, database, source);
            REQUIRE(finishStep(importer) == ModelImporter::State::Ready);
            importer.copyInto(folder.getPath() / "assets/props");

            while(importer.isBusy())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));

            CHECK(countFiles(folder.getPath() / "assets") > filesBefore);
        }

        SUBCASE("cancelled after the last material")
        {
            ModelImporter importer(threadPool, database, source);
            REQUIRE(finishStep(importer) == ModelImporter::State::Ready);
            importer.copyInto(folder.getPath() / "assets/props", {}, "/Shared/Materials");

            while(importer.isBusy())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));

            CHECK(std::filesystem::exists(folder.getPath() / "assets/Shared/Materials/Metal.vlxmaterial"));
        }

        SUBCASE("the folder for the materials is outside the project")
        {
            ModelImporter importer(threadPool, database, source);
            REQUIRE(finishStep(importer) == ModelImporter::State::Ready);
            importer.copyInto(folder.getPath() / "assets/props", {}, "../../../Materials");
            CHECK(finishStep(importer) == ModelImporter::State::CopyFailed);
        }

        SUBCASE("the model file has disappeared")
        {
            ModelImporter importer(threadPool, database, source);
            REQUIRE(finishStep(importer) == ModelImporter::State::Ready);
            std::filesystem::rename(source, folder.getPath() / "downloads/moved.fbx");

            importer.copyInto(folder.getPath() / "assets/props");
            CHECK(finishStep(importer) == ModelImporter::State::CopyFailed);
            CHECK(countFiles(folder.getPath() / "assets") == filesBefore);

            std::filesystem::rename(folder.getPath() / "downloads/moved.fbx", source);
            importer.copyInto(folder.getPath() / "assets/props");
            CHECK(finishStep(importer) == ModelImporter::State::Finished);
            std::filesystem::remove_all(folder.getPath() / "assets/props");
        }

        SUBCASE("the file is no model")
        {
            ModelImporter importer(threadPool, database, folder.write("downloads/broken.fbx", "no model"));
            CHECK(finishStep(importer) == ModelImporter::State::ReadFailed);
        }

        CHECK(countFiles(folder.getPath() / "assets") == filesBefore);
        CHECK(read(texture) == "beside");
    }

    TEST_CASE("Import: the materials of a model become files in the project")
    {
        const TestFolder folder;
        const std::filesystem::path source = folder.write("downloads/lamp.fbx", makeModel({{"wood.png"}, {"D:/art/metal.png", "embedded"}}, {"Wood", "Metal"}));
        folder.write("downloads/wood.png", "beside");
        folder.write("assets/room.vlxscene", "{}");

        AssetDatabase database;
        REQUIRE(database.scan(folder.getPath() / "assets"));
        core::ThreadPool threadPool(2);

        engine::assets::ImportSettings settings;
        settings.materials["Metal"].flutter = 0.5f;

        ModelImporter importer(threadPool, database, source);
        REQUIRE(finishStep(importer) == ModelImporter::State::Ready);
        importer.copyInto(folder.getPath() / "assets", settings, "Materials");
        REQUIRE(finishStep(importer) == ModelImporter::State::Finished);
        REQUIRE(database.scan(folder.getPath() / "assets"));

        for(const auto& [name, texture] : {std::pair("Wood", "wood.png"), std::pair("Metal", "metal.png")})
        {
            CAPTURE(name);
            const engine::assets::MaterialSettings material = importer.getImport().settings.getMaterial(name);
            REQUIRE(material.file);
            CHECK(material.flutter == settings.getMaterial(name).flutter);

            const std::optional<std::filesystem::path> path = database.findPath(*material.file);
            CHECK(path == folder.getPath() / std::format("assets/lamp/Materials/{}.vlxmaterial", name));

            engine::assets::MaterialFile file;
            REQUIRE(engine::assets::loadMaterial(*path, file));
            CHECK(file.flutter == material.flutter);
            REQUIRE(file.baseColorTexture);
            CHECK(database.findPath(file.baseColorTexture->asset) == folder.getPath() / "assets/lamp/textures" / texture);
        }
    }

    TEST_CASE("Import: a model that was copied into the project by hand stays where it is")
    {
        const TestFolder folder;
        const std::filesystem::path outside = folder.write("downloads/wood.png", "outside");
        const std::filesystem::path model = folder.write("assets/lamp.fbx", makeModel({{core::toUtf8(outside)}, {"D:/art/metal.png", "embedded"}, {"D:/art/bark.png"}}));
        const std::filesystem::path bark = folder.write("assets/bark.png", "in the project");

        AssetDatabase database;
        REQUIRE(database.scan(folder.getPath() / "assets"));
        core::ThreadPool threadPool(2);

        ModelImporter importer(threadPool, database, model);
        REQUIRE(finishStep(importer) == ModelImporter::State::Ready);
        CHECK(importer.isInProject());

        importer.copyInto({});
        REQUIRE(finishStep(importer) == ModelImporter::State::Finished);
        CHECK(importer.getModelPath() == model);

        const std::vector<std::filesystem::path> textures = readTexturePaths(model);
        CHECK(textures.at(0) == folder.getPath() / "assets/lamp.fbm/wood.png");
        CHECK(textures.at(1) == folder.getPath() / "assets/lamp.fbm/metal.png");
        CHECK(textures.at(2) == bark);
        CHECK(read(textures.at(0)) == "outside");
        CHECK(read(textures.at(1)) == "embedded");
        CHECK(read(outside) == "outside");
    }
} //namespace vlx::tests
