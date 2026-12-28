#include "settings_json.hpp"

#include "engine/assets/asset_meta.hpp"

#include "vellumix/core/path.hpp"
#include "vellumix/project/project.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace vlx::tests
{
    class TestFolder
    {
    public:
        TestFolder() : m_path(std::filesystem::temp_directory_path() / std::format("vellumix_tests_{}", std::random_device{}()))
        {
            std::filesystem::create_directories(m_path);
        }

        ~TestFolder()
        {
            std::error_code error;
            std::filesystem::remove_all(m_path, error);
        }

        TestFolder(const TestFolder&) = delete;
        TestFolder& operator=(const TestFolder&) = delete;

        std::filesystem::path write(const std::filesystem::path& name, std::string_view text) const
        {
            const std::filesystem::path file = m_path / name;
            std::filesystem::create_directories(file.parent_path());
            std::ofstream(file) << text;
            return file;
        }

        const std::filesystem::path& getPath() const
        {
            return m_path;
        }

    private:
        std::filesystem::path m_path;
    };

    TEST_CASE("Files: a project keeps its values and entries it does not know")
    {
        const TestFolder folder;

        project::Project created;
        created.name = "Test";
        created.engineVersion = "0.0.1";
        created.defaultScene = "scenes/start.vlxscene";
        created.file = folder.getPath() / "created.vlxproject";
        REQUIRE(project::saveProject(created));

        project::Project loaded;
        REQUIRE(project::loadProject(created.file, loaded));
        CHECK(loaded.name == "Test");
        CHECK(loaded.engineVersion == "0.0.1");
        CHECK(loaded.defaultScene == "scenes/start.vlxscene");
        CHECK(loaded.file == created.file);
        CHECK(loaded.getAssetsDirectory() == folder.getPath() / "assets");

        const std::filesystem::path newer = folder.write("newer.vlxproject", R"({"formatVersion": 1, "name": "Old name", "engineVersion": "9.0.0", "newSetting": {"value": 42}})");
        REQUIRE(project::loadProject(newer, loaded));
        CHECK(loaded.defaultScene == "");

        loaded.name = "New name";
        REQUIRE(project::saveProject(loaded));

        std::ifstream stream(newer);
        const nlohmann::json json = nlohmann::json::parse(stream);
        CHECK(json.at("name") == "New name");
        CHECK(json.at("newSetting").at("value") == 42);
    }

    static void checkBrokenProjects(const std::filesystem::path& name)
    {
        const TestFolder folder;
        const std::vector<std::filesystem::path> files
        {
            folder.getPath() / name / "missing.vlxproject",
            folder.write(name / "empty.vlxproject", ""),
            folder.write(name / "cut_off.vlxproject", R"({"formatVersion": 1, "name": "Te)"),
            folder.write(name / "no_name.vlxproject", R"({"formatVersion": 1, "engineVersion": "0.0.1"})"),
            folder.write(name / "future.vlxproject", R"({"formatVersion": 999, "name": "Test", "engineVersion": "0.0.1"})"),
            folder.write(name / "wrong_extension.txt", R"({"formatVersion": 1, "name": "Test", "engineVersion": "0.0.1"})")
        };

        for(const std::filesystem::path& file : files)
        {
            const std::string shownFile = core::toUtf8(file.filename());
            CAPTURE(shownFile);

            project::Project loaded;
            loaded.name = "Untouched";
            bool isLoaded = false;

            CHECK_NOTHROW(isLoaded = project::loadProject(file, loaded));
            CHECK_FALSE(isLoaded);
            CHECK(loaded.name == "Untouched");
        }
    }

    TEST_CASE("Files: a broken or missing project gives false")
    {
        checkBrokenProjects("Project");
    }

    TEST_CASE("Files: a broken or missing project gives false in a folder with foreign letters" * doctest::skip())
    {
        checkBrokenProjects(u8"\u00FC \u041F \u65E5 \U0001F600");
    }

    TEST_CASE("Files: all mesh and material settings of a model come back")
    {
        using namespace engine::assets;

        AssetMeta saved;
        saved.id = AssetId{1};
        saved.importSettings.specularPacking = SpecularPacking::Ordinary;
        saved.importSettings.meshes["Trunk"] = {.detail = engine::DetailLevel::Full, .sway = 0.3f};
        saved.importSettings.meshes["Crown"] = {.detail = engine::DetailLevel::Low, .sway = 1.0f};
        saved.importSettings.materials["Leaf"] = {.alphaMode = AlphaMode::Mask, .doubleSided = true, .compressTextures = false, .subsurface = 0.6f, .subsurfaceColor = {0.2f, 0.8f, 0.1f}, .flutter = 0.7f};
        saved.importSettings.materials["Bark"] = {.alphaMode = AlphaMode::Opaque, .doubleSided = false};

        const TestFolder folder;
        const std::filesystem::path file = getMetaPath(folder.getPath() / "tree.fbx");
        REQUIRE(file.filename() == "tree.fbx.vlxmeta");
        REQUIRE(saveAssetMeta(file, saved));

        AssetMeta loaded;
        REQUIRE(loadAssetMeta(file, loaded));
        CHECK(loaded.id == saved.id);
        CHECK(loaded.importSettings.specularPacking == SpecularPacking::Ordinary);

        for(const char* name : {"Trunk", "Crown"})
        {
            CAPTURE(name);
            const MeshSettings expected = saved.importSettings.getMesh(name);
            const MeshSettings mesh = loaded.importSettings.getMesh(name);

            CHECK(mesh.detail == expected.detail);
            CHECK(mesh.sway == expected.sway);
        }

        for(const char* name : {"Leaf", "Bark"})
        {
            CAPTURE(name);
            const MaterialSettings expected = saved.importSettings.getMaterial(name);
            const MaterialSettings material = loaded.importSettings.getMaterial(name);

            CHECK(material.alphaMode == expected.alphaMode);
            CHECK(material.doubleSided == expected.doubleSided);
            CHECK(material.compressTextures == expected.compressTextures);
            CHECK(material.subsurface == expected.subsurface);
            CHECK(material.subsurfaceColor == expected.subsurfaceColor);
            CHECK(material.flutter == expected.flutter);
        }
    }

    static std::vector<nlohmann::json> getOtherValues(const nlohmann::json& value)
    {
        if(value.is_boolean())
            return {!value.get<bool>()};

        if(value.is_number_integer())
            return {value.get<uint64_t>() + 1, value.get<uint64_t>() * 2, value.get<uint64_t>() / 2};

        if(value.is_number())
            return {value.get<double>() * 0.5, value.get<double>() * 2.0, value.get<double>() + 1.0};

        return {"off", "low", "medium", "high", "full", "normal", "quality", "fsr", "dlss", "fxaa", "taa", "agx", "clamp", "lit", "roughness"};
    }

    TEST_CASE("Files: every value written to settings.json is read back")
    {
        const nlohmann::json defaults = editor::describeSettings({});
        REQUIRE_FALSE(defaults.empty());

        for(const auto& [name, value] : defaults.items())
        {
            CAPTURE(name);
            bool isReadBack = false;

            for(const nlohmann::json& other : getOtherValues(value))
            {
                if(other == value)
                    continue;

                nlohmann::json written;
                written[name] = other;
                editor::EditorSettings settings;

                try
                {
                    editor::readSettings(written, settings);
                }
                catch(const std::invalid_argument&)
                {
                    continue;
                }

                const nlohmann::json described = editor::describeSettings(settings).at(name);
                isReadBack |= other.is_number() ? described.get<float>() == other.get<float>() : described == other;
            }

            CHECK_MESSAGE(isReadBack, "readSettings() ignores this setting, or getOtherValues() has no other valid value for it");
        }
    }
} //namespace vlx::tests
