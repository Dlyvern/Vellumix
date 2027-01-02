#include "player_settings.hpp"
#include "settings_files.hpp"
#include "settings_json.hpp"
#include "test_folder.hpp"

#include "engine/settings/setting.hpp"
#include "engine/settings/setting_levels.hpp"
#include "engine/settings/settings_file.hpp"
#include "engine/settings/settings_layers.hpp"

#include "vellumix/core/path.hpp"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace vlx::tests
{
    using engine::Setting;
    using engine::SettingLevels;
    using engine::Settings;
    using engine::SettingScope;
    using engine::SettingSection;
    using engine::SettingsFile;
    using engine::SettingsLayer;
    using engine::SettingsLayers;
    using engine::SettingValue;

    static SettingsFile parse(SettingsLayer layer, std::string_view text)
    {
        SettingsFile file(layer, {}, "");
        file.parse(text);
        return file;
    }

    static Settings resolve(std::string_view project, std::string_view person)
    {
        return SettingsLayers(parse(SettingsLayer::Project, project), parse(SettingsLayer::Person, person)).getSettings();
    }

    static std::string readText(const std::filesystem::path& path)
    {
        std::ifstream stream(path);
        return std::string(std::istreambuf_iterator<char>(stream), {});
    }

    static SettingValue getOtherValue(const Setting& setting)
    {
        const SettingValue value = setting.read({});

        switch(setting.getType())
        {
            case Setting::Type::Toggle: return !std::get<bool>(value);
            case Setting::Type::Number: return std::get<float>(value) == setting.getMaximum() ? setting.getMinimum() : setting.getMaximum();
            case Setting::Type::Text: return std::string("A graphics card (TM)");
            case Setting::Type::Size: return std::string("2560x1080");
            case Setting::Type::Color: return std::string("#b4c8ff");
            case Setting::Type::Whole:
            {
                const int64_t largest = static_cast<int64_t>(setting.getMaximum());
                return std::get<int64_t>(value) == largest ? static_cast<int64_t>(setting.getMinimum()) : largest;
            }

            case Setting::Type::Option: break;
        }

        const std::vector<std::string>& options = setting.getOptions();
        return std::get<std::string>(value) == options.front() ? options.back() : options.front();
    }

    TEST_CASE("Settings: names are unique and every default is an allowed value")
    {
        std::set<std::string> names;

        for(const SettingSection& section : engine::getSettingSections())
        {
            CHECK((section.level.empty() || engine::getSetting(section.level).isLevel()));

            for(const Setting& setting : section.settings)
            {
                CAPTURE(setting.getName());
                CHECK(names.insert(setting.getName()).second);
                CHECK(engine::findSetting(setting.getName()) == &setting);
                CHECK_FALSE(setting.getDescription().empty());
                CHECK_FALSE(setting.getDescription().find(';') != std::string::npos);

                if(setting.isLevel())
                    continue;

                const SettingValue value = setting.read({});
                CHECK(setting.limit(value) == value);
                CHECK(setting.parse(setting.format(value)) == value);
            }
        }

        CHECK(engine::findSetting("does_not_exist") == nullptr);
    }

    TEST_CASE("Settings: every value written to settings.ini is read back")
    {
        const std::map<SettingsLayer, std::set<SettingScope>> scopes
        {
            {SettingsLayer::Project, {SettingScope::Everywhere, SettingScope::Project, SettingScope::Game}},
            {SettingsLayer::Person, {SettingScope::Everywhere, SettingScope::Person, SettingScope::Editor}},
            {SettingsLayer::Player, {SettingScope::Everywhere, SettingScope::Person, SettingScope::Game}}
        };

        for(const auto& [layer, allowed] : scopes)
        {
            const TestFolder folder;
            const std::filesystem::path path = folder.getPath() / "Config" / "settings.ini";
            SettingsFile written(layer, path, "; A test\n");

            for(const SettingSection& section : engine::getSettingSections())
                for(const Setting& setting : section.settings)
                    if(!setting.isLevel() && allowed.contains(section.scope))
                        written.set(setting.getName(), getOtherValue(setting));

            written.set("shadow_level", std::string("ultra"));
            written.save();

            SettingsFile loaded(layer, path, "");
            loaded.load();
            CHECK(loaded.getProblems().empty());
            REQUIRE(loaded.find("shadow_level"));
            CHECK(*loaded.find("shadow_level") == SettingValue(std::string("ultra")));

            Settings settings;
            loaded.apply(settings, SettingLevels::getDefault());

            for(const SettingSection& section : engine::getSettingSections())
            {
                for(const Setting& setting : section.settings)
                {
                    if(setting.isLevel())
                        continue;

                    CAPTURE(setting.getName());
                    CHECK((setting.read(settings) == getOtherValue(setting)) == allowed.contains(section.scope));
                }
            }
        }
    }

    TEST_CASE("Settings: a new file holds every setting as default and changes nothing")
    {
        const TestFolder folder;
        SettingsFile file(SettingsLayer::Person, folder.getPath() / "settings.ini", "; A test\n");
        file.create();

        const std::string text = readText(file.getPath());
        CHECK(text.starts_with("; A test\n"));
        CHECK(text.find("\nshadow_resolution = default\n") != std::string::npos);
        CHECK(text.find("512, 1024, 2048 or 4096. Vellumix uses 2048.") != std::string::npos);
        CHECK(text.find("\noverall = default\n") != std::string::npos);
        CHECK(text.find("\nexposure = ") == std::string::npos);
        CHECK(text.find("\nwindow_mode = ") == std::string::npos);

        file.load();
        CHECK(file.getProblems().empty());

        for(const SettingSection& section : engine::getSettingSections())
            for(const Setting& setting : section.settings)
                CHECK(file.find(setting.getName()) == nullptr);
    }

    TEST_CASE("Settings: the person counts more than the project, the project more than Vellumix")
    {
        CHECK(resolve("", "").shadows.resolution == 2048);
        CHECK(resolve("shadow_resolution = 4096", "").shadows.resolution == 4096);
        CHECK(resolve("shadow_resolution = 4096", "shadow_resolution = default").shadows.resolution == 4096);
        CHECK(resolve("shadow_resolution = 4096", "shadow_resolution = 512").shadows.resolution == 512);
        CHECK(resolve("shadow_resolution = 4096", "overall = low").shadows.resolution == 1024);
        CHECK(resolve("overall = low", "shadow_resolution = 2048").shadows.resolution == 2048);
    }

    TEST_CASE("Settings: a single setting counts more than its level, a level more than overall")
    {
        const Settings settings = resolve("", "overall = low\nshadow_level = ultra\nshadow_detail = normal");

        CHECK(settings.shadows.resolution == 4096);
        CHECK(settings.shadows.localResolution == 2048);
        CHECK(settings.shadows.detail == engine::DetailLevel::Normal);
        CHECK(settings.modelDetail == engine::DetailLevel::Low);
        CHECK(settings.upscaling == engine::Upscaling::Performance);
    }

    TEST_CASE("Settings: low switches the slow effects off, the other levels leave them alone")
    {
        constexpr std::string_view k_effects = "soft_sun_shadows = on\ncontact_shadows = on\nbounced_light = on\nreflections = on";

        for(const std::string_view level : SettingLevels::k_names)
        {
            CAPTURE(level);
            const Settings settings = resolve(k_effects, "overall = " + std::string(level));
            const bool on = level != "low";

            CHECK(settings.shadows.softSun == on);
            CHECK(settings.contactShadows.enabled == on);
            CHECK(settings.bouncedLight.enabled == on);
            CHECK(settings.reflections.enabled == on);
        }
    }

    TEST_CASE("Settings: ultra brings back every pixel and the full textures, low only the small textures")
    {
        constexpr std::string_view k_project = "render_scale = 50\ntexture_quality = low";

        const Settings unchanged = resolve(k_project, "");
        CHECK(unchanged.renderScale == 50);
        CHECK(unchanged.textureQuality == engine::DetailLevel::Low);

        const Settings ultra = resolve(k_project, "overall = ultra");
        CHECK(ultra.renderScale == 100);
        CHECK(ultra.textureQuality == engine::DetailLevel::Full);

        const Settings low = resolve("", "overall = low");
        CHECK(low.renderScale == 100);
        CHECK(low.textureQuality == engine::DetailLevel::Low);
        CHECK(low.farDetail == engine::DetailLevel::High);

        CHECK(resolve("", "").farDetail == engine::DetailLevel::Full);
        CHECK(resolve("far_detail = low", "overall = medium").farDetail == engine::DetailLevel::Full);
        CHECK(resolve("", "overall = ultra\nfar_detail = normal").farDetail == engine::DetailLevel::Normal);
        CHECK(resolve("", "").textureQuality == engine::DetailLevel::Full);
        CHECK(resolve("", "overall = low\nrender_scale = 25").renderScale == 25);
    }

    TEST_CASE("Settings: low makes the light probes cheaper, but keeps their detail and the other levels leave them alone")
    {
        constexpr std::string_view k_project = "probe_area_width = 48\nprobe_area_height = 24\nprobe_looks = 32\nprobe_relights = 2048\nprobe_picture_memory = 2048\nprobe_detail = high";

        for(const std::string_view level : SettingLevels::k_names)
        {
            CAPTURE(level);
            const engine::ProbeSettings probes = resolve(k_project, "light_level = " + std::string(level)).probes;
            const bool low = level == "low";

            CHECK(probes.areaWidth == (low ? 16.0f : 48.0f));
            CHECK(probes.areaHeight == (low ? 8.0f : 24.0f));
            CHECK(probes.looksPerFrame == (low ? 4u : 32u));
            CHECK(probes.relightsPerFrame == (low ? 256u : 2048u));
            CHECK(probes.cacheMegabytes == (low ? 256u : 2048u));
            CHECK(probes.detail == engine::DetailLevel::High);
            CHECK(probes.coarseGrid);
            CHECK(probes.manyBounces);
            CHECK(probes.reflections);
        }

        CHECK(resolve("", "overall = low").probes.areaWidth == 16.0f);
        CHECK(resolve("", "overall = low\nprobe_area_width = 32").probes.areaWidth == 32.0f);
    }

    TEST_CASE("Settings: a project can change what a level means")
    {
        constexpr std::string_view k_project = "[Level low]\nshadow_resolution = 512\nprobe_looks = 2\ncloud_quality = default\n[Shadows]\nshadow_resolution = 4096";

        const Settings low = resolve(k_project, "overall = low");
        CHECK(low.shadows.resolution == 512);
        CHECK(low.probes.looksPerFrame == 2);
        CHECK(low.probes.relightsPerFrame == 256);
        CHECK(low.sky.cloudQuality == engine::CloudQuality::Low);

        const Settings untouched = resolve(k_project, "");
        CHECK(untouched.shadows.resolution == 4096);
        CHECK(untouched.probes.looksPerFrame == 16);

        const SettingsFile again = parse(SettingsLayer::Project, parse(SettingsLayer::Project, k_project).format());
        CHECK(again.getProblems().empty());
        REQUIRE(again.getLevels().find(0, "probe_looks"));
        CHECK(*again.getLevels().find(0, "probe_looks") == SettingValue(int64_t{2}));
        CHECK(again.getLevels().getValues(0).size() == 2);
        CHECK(again.getLevels().getValues(1).empty());
    }

    TEST_CASE("Settings: a mistake uses the default, names its line and leaves the rest working")
    {
        const SettingsFile file = parse(SettingsLayer::Person,
            "[Shadows]\n"
            "shadow_resolution = 2O48\n"
            "shadow_distance = 50\n"
            "\n"
            "shadow_quallity = high\n"
            "sharpness = 7\n"
            "vsync\n"
            "exposure = 3\n"
            "[Level low]\n"
            "cloud_quality = high\n"
            "max_fps = 12.5\n");

        std::vector<int> lines;

        for(const SettingsFile::Problem& problem : file.getProblems())
            lines.push_back(problem.line);

        CHECK(lines == std::vector<int>{2, 5, 6, 7, 8, 9});
        CHECK(file.getProblems().front().text == "shadow_resolution must be 512, 1024, 2048 or 4096, not \"2O48\", using the default");

        Settings settings;
        file.apply(settings, SettingLevels::getDefault());
        CHECK(settings.shadows.resolution == 2048);
        CHECK(settings.shadows.distance == 50.0f);
        CHECK(settings.sharpness == 1.0f);
        CHECK(settings.exposure == 15.0f);
        CHECK(settings.maxFps == 0);

        for(const std::string_view text : {"[", "]", "=", "= 3", "[]", "vsync =", "sharpness = nan", "sharpness = 0,5", "max_fps = 99999999999999999999", "\xFF\xFE\x01 = \x02"})
        {
            CAPTURE(text);
            Settings unchanged;
            parse(SettingsLayer::Person, text).apply(unchanged, SettingLevels::getDefault());
            CHECK(unchanged.vsync);
            CHECK(unchanged.sharpness == 0.3f);
            CHECK(unchanged.maxFps == 0);
        }
    }

    TEST_CASE("Settings: a resolution is read in every usual way of writing it, a wrong one uses the default")
    {
        const auto read = [](std::string_view text)
        {
            const SettingsFile file = parse(SettingsLayer::Player, "resolution = " + std::string(text));
            Settings settings;
            file.apply(settings, SettingLevels::getDefault());
            return std::pair(engine::getSetting("resolution").format(engine::getSetting("resolution").read(settings)), file.getProblems().size());
        };

        const std::string normal = engine::getSetting("resolution").format(engine::getSetting("resolution").read({}));

        CHECK(read("1920x1080") == std::pair(std::string("1920x1080"), size_t{0}));
        CHECK(read("1920 X 1080") == std::pair(std::string("1920x1080"), size_t{0}));
        CHECK(read("100x99999") == std::pair(std::string("320x16384"), size_t{1}));

        for(const std::string_view text : {"", "x", "1920", "1920x", "x1080", "-1920x1080", "1920x1080x60", "1920.5x1080", "1920,1080", "99999999999x1080", "big"})
        {
            CAPTURE(text);
            CHECK(read(text) == std::pair(normal, size_t{1}));
        }
    }

    TEST_CASE("Settings: a player finds a file with everything the game chose and can change it")
    {
        const TestFolder folder;
        const std::filesystem::path path = folder.getPath() / core::fromUtf8("Caf\xC3\xA9") / "settings.ini";
        const SettingsFile chosen = parse(SettingsLayer::Project, "window_mode = window\nresolution = 1280x720\nexposure = 3\nshadow_level = low");

        const Settings untouched = game::openPlayerSettings("Test game", chosen, path).getSettings();
        CHECK(untouched.window.mode == engine::WindowSettings::Mode::Window);
        CHECK(untouched.window.resolution.width == 1280);
        CHECK(untouched.window.resolution.height == 720);
        CHECK(untouched.exposure == 3.0f);
        CHECK(untouched.shadows.resolution == 1024);

        const std::string text = readText(path);
        CHECK(text.starts_with("; Settings of Test game on this computer."));
        CHECK(text.find("Choose fullscreen or window. This game uses window.\nwindow_mode = default\n") != std::string::npos);
        CHECK(text.find("This game uses 1280x720.\nresolution = default\n") != std::string::npos);
        CHECK(text.find("This game uses 1024.\nshadow_resolution = default\n") != std::string::npos);
        CHECK(text.find("\noverall = default\n") != std::string::npos);
        CHECK(text.find("\ngpu = default\n") != std::string::npos);
        CHECK(text.find("\nexposure = ") == std::string::npos);
        CHECK(text.find("Vellumix uses") == std::string::npos);

        const std::string changed = "window_mode = fullscreen\nexposure = 9\nvsync = maybe\nshadow_resolution = 4096\n[Level low]\ncloud_quality = high\n";
        std::ofstream(path) << changed;
        const SettingsLayers layers = game::openPlayerSettings("Test game", chosen, path);
        const Settings settings = layers.getSettings();
        CHECK(settings.window.mode == engine::WindowSettings::Mode::Fullscreen);
        CHECK(settings.window.resolution.width == 1280);
        CHECK(settings.exposure == 3.0f);
        CHECK(settings.vsync);
        CHECK(settings.shadows.resolution == 4096);
        CHECK(layers.getFile(SettingsLayer::Player).getProblems().size() == 3);
        CHECK(readText(path) == changed);

        std::filesystem::remove(path);
        CHECK(game::openPlayerSettings("Test game", chosen, path).getSettings().window.mode == engine::WindowSettings::Mode::Window);
        CHECK(readText(path) == text);
        CHECK(game::openPlayerSettings("Test game", chosen, {}).getSettings().window.mode == engine::WindowSettings::Mode::Window);
    }

    TEST_CASE("Settings: the project decides about shaders, a player neither sees nor changes it")
    {
        CHECK(Settings().shaders.compileAtStart);
        CHECK(Settings().shaders.whenMissing == engine::WhenMissing::Wait);

        const TestFolder folder;
        const std::filesystem::path path = folder.getPath() / "settings.ini";
        const SettingsFile chosen = parse(SettingsLayer::Project, "compile_shaders_at_start = off\nshader_not_ready = show_later");
        CHECK(chosen.getProblems().empty());

        const Settings untouched = game::openPlayerSettings("Test game", chosen, path).getSettings();
        CHECK_FALSE(untouched.shaders.compileAtStart);
        CHECK(untouched.shaders.whenMissing == engine::WhenMissing::ShowLater);
        CHECK(readText(path).find("shader") == std::string::npos);

        std::ofstream(path) << "compile_shaders_at_start = on\nshader_not_ready = wait\n";
        const Settings changed = game::openPlayerSettings("Test game", chosen, path).getSettings();
        CHECK_FALSE(changed.shaders.compileAtStart);
        CHECK(changed.shaders.whenMissing == engine::WhenMissing::ShowLater);
    }

    TEST_CASE("Settings: a player picks how far the world loads, the project what happens when it is not ready")
    {
        CHECK(Settings().world.distancePercent == 100);
        CHECK(Settings().world.whenMissing == engine::WhenMissing::Wait);

        const TestFolder folder;
        const std::filesystem::path path = folder.getPath() / "settings.ini";
        const SettingsFile chosen = parse(SettingsLayer::Project, "world_distance = 75\nworld_not_ready = show_later");
        CHECK(chosen.getProblems().empty());

        const Settings untouched = game::openPlayerSettings("Test game", chosen, path).getSettings();
        CHECK(untouched.world.getDistanceShare() == doctest::Approx(0.75f));
        CHECK(untouched.world.whenMissing == engine::WhenMissing::ShowLater);
        CHECK(readText(path).find("world_distance") != std::string::npos);
        CHECK(readText(path).find("world_not_ready") == std::string::npos);

        std::ofstream(path) << "world_distance = 50\nworld_not_ready = wait\n";
        const Settings changed = game::openPlayerSettings("Test game", chosen, path).getSettings();
        CHECK(changed.world.distancePercent == 50);
        CHECK(changed.world.whenMissing == engine::WhenMissing::ShowLater);
    }

    TEST_CASE("Settings: only the editor knows the code editor, neither a project nor a player")
    {
        CHECK(Settings().codeEditor == engine::CodeEditor::Automatic);
        CHECK(resolve("", "code_editor = system").codeEditor == engine::CodeEditor::System);

        const SettingsFile project = parse(SettingsLayer::Project, "code_editor = vscode");
        REQUIRE(project.getProblems().size() == 1);
        CHECK(project.getProblems().front().text == "code_editor works only in the settings of the editor, the line is ignored");
        CHECK(parse(SettingsLayer::Project, "").format().find("code_editor") == std::string::npos);
        CHECK(parse(SettingsLayer::Player, "").format().find("code_editor") == std::string::npos);
        CHECK(parse(SettingsLayer::Person, "").format().find("\ncode_editor = default\n") != std::string::npos);
    }

    TEST_CASE("Settings: files from other text editors are read")
    {
        const Settings settings = resolve("", "\xEF\xBB\xBF[DISPLAY]\r\n\tVSync =\tOff ; my own note\r\n# max_fps = 10\r\n; max_fps = 20\r\nMAX_FPS=30\r\nshadow_detail = FULL\r\ngpu = Some Card 780M");

        CHECK_FALSE(settings.vsync);
        CHECK(settings.maxFps == 30);
        CHECK(settings.shadows.detail == engine::DetailLevel::Full);
        CHECK(settings.gpu == "Some Card 780M");
    }

    TEST_CASE("Settings: a color is written like on a web page, and white changes nothing")
    {
        const Setting& setting = engine::getSetting("color_shadows");
        CHECK(setting.parse("#FFC080") == SettingValue(std::string("#ffc080")));
        CHECK(setting.parse("ffc080") == SettingValue(std::string("#ffc080")));
        CHECK_THROWS(setting.parse("#ffc08"));
        CHECK_THROWS(setting.parse("#ffc08z"));
        CHECK_THROWS(setting.parse("orange"));

        for(uint32_t value = 0; value < 256; ++value)
        {
            const std::string text = std::format("#{:02x}{:02x}{:02x}", value, 255 - value, value / 2);
            CAPTURE(text);
            CHECK(setting.parse(text) == SettingValue(text));
        }

        CHECK_FALSE(resolve("color_shadows = #ffffff", "").colorGrading.changesPicture());

        const SettingsFile file = parse(SettingsLayer::Project, "color_shadows = #804020 ; brown\n# color_midtones = #000000\ncolor_highlights = blue");
        REQUIRE(file.find("color_shadows"));
        CHECK(*file.find("color_shadows") == SettingValue(std::string("#804020")));
        CHECK(file.find("color_midtones") == nullptr);
        REQUIRE(file.getProblems().size() == 1);
        CHECK(file.getProblems().front().text == "color_highlights must be a color like #ffc080, not \"blue\", using the default");

        const math::Vec3 brown = resolve("color_shadows = #804020", "").colorGrading.shadows.color;
        CHECK(brown.r == doctest::Approx(0.2159f).epsilon(0.001));
        CHECK(brown.g == doctest::Approx(0.0513f).epsilon(0.001));
        CHECK(brown.b == doctest::Approx(0.0144f).epsilon(0.01));
    }

    TEST_CASE("Settings: saving keeps what was written by hand and lines that Vellumix does not know")
    {
        const TestFolder folder;
        const std::filesystem::path path = folder.write("settings.ini", "[Display]\nmax_fps = 60\n[New things]\nfuture_setting = 5\n");

        SettingsFile file(SettingsLayer::Person, path, "");
        file.load();
        file.set("vsync", false);

        folder.write("settings.ini", "[Display]\nmax_fps = 90\nbloom = off\n[New things]\nfuture_setting = 5\n");
        file.save();

        SettingsFile loaded(SettingsLayer::Person, path, "");
        loaded.load();
        REQUIRE(loaded.find("vsync"));
        REQUIRE(loaded.find("max_fps"));
        REQUIRE(loaded.find("bloom"));
        CHECK(*loaded.find("vsync") == SettingValue(false));
        CHECK(*loaded.find("max_fps") == SettingValue(int64_t{90}));
        CHECK(*loaded.find("bloom") == SettingValue(false));
        CHECK(readText(path).find("[New things]\nfuture_setting = 5\n") != std::string::npos);

        std::filesystem::remove(path);
        file.set("max_fps", int64_t{30});
        file.save();
        loaded.load();
        CHECK(loaded.find("vsync") == nullptr);
        CHECK(loaded.find("bloom") == nullptr);
        CHECK(*loaded.find("max_fps") == SettingValue(int64_t{30}));
    }

    TEST_CASE("Settings: choosing the value of the layer below is stored as default")
    {
        SettingsLayers layers(parse(SettingsLayer::Project, "max_fps = 60"), parse(SettingsLayer::Person, ""));

        layers.set(SettingsLayer::Person, "max_fps", int64_t{30});
        CHECK(layers.getSettings().maxFps == 30);
        CHECK(layers.getSettings(SettingsLayer::Project).maxFps == 60);

        layers.set(SettingsLayer::Person, "max_fps", int64_t{60});
        CHECK(layers.getFile(SettingsLayer::Person).find("max_fps") == nullptr);

        layers.set(SettingsLayer::Project, "max_fps", int64_t{144});
        CHECK(layers.getSettings().maxFps == 144);

        layers.reset(SettingsLayer::Project, "max_fps");
        CHECK(layers.getSettings().maxFps == 0);
    }

    TEST_CASE("Settings: a chosen level replaces single choices and can be taken back")
    {
        SettingsLayers layers(parse(SettingsLayer::Project, ""), parse(SettingsLayer::Person, "shadow_resolution = 512\nbounced_light = on\nmax_fps = 30\nsky_level = low"));
        CHECK(layers.hasOwnQuality(SettingsLayer::Person));
        CHECK_FALSE(layers.hasOwnQuality(SettingsLayer::Project));

        for(size_t level = 0; level < SettingLevels::k_names.size(); ++level)
        {
            CAPTURE(level);
            layers.setLevel(SettingsLayer::Person, level);
            CHECK(layers.getLevels().isCurrent(level, layers.getSettings()));
        }

        CHECK(layers.getSettings().maxFps == 30);

        layers.setLevel(SettingsLayer::Person, std::nullopt);
        CHECK_FALSE(layers.hasOwnQuality(SettingsLayer::Person));
        CHECK(layers.getSettings().shadows.resolution == 2048);
        CHECK(layers.getSettings().maxFps == 30);
    }

    TEST_CASE("Settings: the values of an old settings.json are taken over once")
    {
        const TestFolder folder;
        const std::filesystem::path path = folder.getPath() / "settings.ini";

        editor::EditorSettings old;
        old.antiAliasing = engine::AntiAliasing::Off;
        old.bouncedLight.enabled = true;
        old.upscaling = engine::Upscaling::Quality;
        old.upscalingMethod = engine::UpscalingMethod::Dlss;
        old.exposure = 0.0f;
        nlohmann::json json = editor::describeSettings(old);
        json["formatVersion"] = 1;
        folder.write("settings.json", json.dump());

        const SettingsLayers layers = editor::openSettings(path, {});
        const Settings settings = layers.getSettings();
        CHECK(settings.antiAliasing == engine::AntiAliasing::Off);
        CHECK(settings.bouncedLight.enabled);
        CHECK(settings.upscaling == engine::Upscaling::Quality);
        CHECK(settings.upscalingMethod == engine::UpscalingMethod::Dlss);
        CHECK(settings.exposure == 15.0f);
        CHECK(layers.getFile(SettingsLayer::Person).find("vsync") == nullptr);
        CHECK(readText(path).find("\nupscaler = dlss\n") != std::string::npos);
        CHECK_FALSE(std::filesystem::exists(folder.getPath() / "settings.json"));
        CHECK(readText(folder.getPath() / "settings.json.old") == json.dump());

        std::filesystem::remove(path);
        CHECK(editor::openSettings(path, {}).getSettings().antiAliasing == engine::AntiAliasing::Fxaa);
        CHECK(std::filesystem::exists(path));
    }

    TEST_CASE("Settings: opening writes no file for a hidden editor and none into the project")
    {
        const TestFolder folder;
        const std::filesystem::path projectFile = folder.getPath() / "Config" / "settings.ini";

        CHECK(editor::openSettings({}, projectFile).getSettings().vsync);
        CHECK(std::filesystem::is_empty(folder.getPath()));

        folder.write("Config/settings.ini", "[Look]\nexposure_compensation = 1");
        CHECK(editor::openSettings({}, projectFile).getSettings().autoExposure.compensation == 1.0f);
    }

    TEST_CASE("Settings: the arguments of settings_set match the values that settings_get returns")
    {
        const nlohmann::json arguments = editor::describeArguments({{"vsync", "A note"}});
        nlohmann::json values = editor::describeSettings({});
        values.erase("gpu");

        CHECK(arguments.size() == values.size());
        CHECK(arguments.at("vsync").at("description") == "A note");
        CHECK(arguments.at("shadow_resolution").at("enum") == nlohmann::json{512, 1024, 2048, 4096});
        CHECK(arguments.at("max_fps").at("maximum") == 1000);

        for(const auto& [name, value] : values.items())
        {
            CAPTURE(name);
            CHECK(arguments.contains(name));
        }
    }
} //namespace vlx::tests
