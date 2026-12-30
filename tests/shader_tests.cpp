#include "test_folder.hpp"
#include "wait_for.hpp"

#include "shader/make_shader.hpp"
#include "shader/material_compiler.hpp"
#include "shader/material_shader.hpp"
#include "shader/shader_compiler.hpp"
#include "shader/shader_writer.hpp"
#include "shader/texture_content.hpp"

#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_cache.hpp"
#include "engine/assets/shader_graph.hpp"
#include "engine/assets/shader_plan.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/ui/node_view.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

namespace vlx::tests
{
    using editor::CompiledMaterial;
    using editor::MaterialCompiler;
    using editor::MaterialShader;
    using editor::ShaderCompiler;
    using editor::ShaderWriter;
    using engine::assets::AssetReference;
    using engine::assets::LineProblem;
    using engine::assets::MaterialFile;
    using engine::assets::NumberRange;
    using engine::assets::ShaderCache;
    using engine::assets::ShaderEnd;
    using engine::assets::ShaderGraph;
    using engine::assets::ShaderLine;
    using engine::assets::ShaderNode;
    using engine::assets::ShaderNodeKind;
    using engine::assets::ShaderNodeType;
    using engine::assets::ShaderPlan;
    using engine::assets::ShaderStep;
    using engine::assets::ShaderValueType;
    using engine::assets::SurfaceInput;
    using engine::assets::TextureContent;

    static constexpr const char* k_previewShader = "preview_material.frag";

    static ShaderEnd surface(SurfaceInput input)
    {
        return {ShaderGraph::k_surface, static_cast<uint32_t>(input)};
    }

    static uint32_t addMath(ShaderGraph& graph, ShaderNodeType type, const ShaderEnd& a, const ShaderEnd& b)
    {
        const uint32_t box = graph.add({.type = type});
        graph.join({a, {box, 0}});
        graph.join({b, {box, 1}});
        return box;
    }

    static ShaderNode makeTexture(const std::string& path, TextureContent content)
    {
        return {.type = ShaderNodeType::Texture, .texture = AssetReference{{}, path}, .content = content};
    }

    static ShaderGraph makeMixed()
    {
        ShaderGraph graph;
        const uint32_t stone = graph.add(makeTexture("stone.png", TextureContent::Color));
        const uint32_t moss = graph.add({.type = ShaderNodeType::Color, .color = {0.1f, 0.5f, 0.2f}});
        const uint32_t mask = graph.add(makeTexture("mask.png", TextureContent::Numbers));
        const uint32_t normal = graph.add(makeTexture("normal.png", TextureContent::Normal));
        const uint32_t number = graph.add({.type = ShaderNodeType::Number, .number = 0.25f});

        const uint32_t mix = addMath(graph, ShaderNodeType::Mix, {stone}, {moss});
        graph.join({{mask, 1}, {mix, 2}});

        const uint32_t sum = addMath(graph, ShaderNodeType::Add, {mask, 2}, {number});
        const uint32_t product = addMath(graph, ShaderNodeType::Multiply, {mix}, {number});

        graph.join({{mix}, surface(SurfaceInput::BaseColor)});
        graph.join({{normal}, surface(SurfaceInput::Normal)});
        graph.join({{sum}, surface(SurfaceInput::Roughness)});
        graph.join({{stone, 4}, surface(SurfaceInput::Metallic)});
        graph.join({{mask, 3}, surface(SurfaceInput::Occlusion)});
        graph.join({{product}, surface(SurfaceInput::Glow)});
        graph.join({{number}, surface(SurfaceInput::Subsurface)});
        graph.join({{stone, 4}, surface(SurfaceInput::Opacity)});
        return graph;
    }

    static std::string getSetup(const ShaderGraph& graph)
    {
        return ShaderPlan(graph).getSetup();
    }

    TEST_CASE("Shader graph: an input has one line, boxes take their lines with them")
    {
        ShaderGraph graph;
        const uint32_t first = graph.add({.type = ShaderNodeType::Color});
        const uint32_t second = graph.add({.type = ShaderNodeType::Color});
        CHECK(first != second);
        CHECK(first != ShaderGraph::k_surface);

        graph.join({{first}, surface(SurfaceInput::BaseColor)});
        graph.join({{second}, surface(SurfaceInput::BaseColor)});
        CHECK(graph.getLines().size() == 1);
        CHECK(graph.findSource(surface(SurfaceInput::BaseColor)) == ShaderEnd{second});

        graph.remove(second);
        CHECK(graph.getLines().empty());
        CHECK_FALSE(graph.isJoined(SurfaceInput::BaseColor));
        CHECK(graph.find(second) == nullptr);

        graph.remove(ShaderGraph::k_surface);
        CHECK(graph.find(ShaderGraph::k_surface) != nullptr);
    }

    TEST_CASE("Shader graph: lines that can not work are refused")
    {
        ShaderGraph graph;
        const uint32_t color = graph.add({.type = ShaderNodeType::Color});
        const uint32_t number = graph.add({.type = ShaderNodeType::Number});
        const uint32_t first = graph.add({.type = ShaderNodeType::Multiply});
        const uint32_t second = graph.add({.type = ShaderNodeType::Add});

        CHECK(graph.check({{color}, surface(SurfaceInput::BaseColor)}) == LineProblem::None);
        CHECK(graph.check({{number}, surface(SurfaceInput::BaseColor)}) == LineProblem::None);
        CHECK(graph.check({{number}, surface(SurfaceInput::Roughness)}) == LineProblem::None);
        CHECK(graph.check({{color}, surface(SurfaceInput::Roughness)}) == LineProblem::ColorIntoNumber);
        CHECK(graph.check({{number}, surface(SurfaceInput::Opacity)}) == LineProblem::None);
        CHECK(graph.check({{color}, surface(SurfaceInput::Opacity)}) == LineProblem::ColorIntoNumber);
        CHECK(graph.check({{number}, surface(SurfaceInput::CutOut)}) == LineProblem::NotReady);
        CHECK(graph.check({{number, 1}, surface(SurfaceInput::Roughness)}) == LineProblem::Unknown);
        CHECK(graph.check({{number}, {99, 0}}) == LineProblem::Unknown);

        graph.join({{first}, {second, 0}});
        CHECK(graph.check({{second}, {first, 0}}) == LineProblem::Circle);
        CHECK(graph.check({{first}, {first, 1}}) == LineProblem::Circle);

        graph.join({{second}, surface(SurfaceInput::Roughness)});
        CHECK(graph.check({{number}, {first, 0}}) == LineProblem::None);
        CHECK(graph.check({{color}, {first, 0}}) == LineProblem::ColorIntoNumber);
    }

    TEST_CASE("Shader graph: a color makes the result a color")
    {
        ShaderGraph graph;
        const uint32_t color = graph.add({.type = ShaderNodeType::Color});
        const uint32_t number = graph.add({.type = ShaderNodeType::Number});
        const uint32_t numbers = addMath(graph, ShaderNodeType::Add, {number}, {number});
        const uint32_t colors = addMath(graph, ShaderNodeType::Multiply, {numbers}, {color});

        CHECK(graph.getType({numbers}) == ShaderValueType::Number);
        CHECK(graph.getType({colors}) == ShaderValueType::Color);

        const uint32_t mix = addMath(graph, ShaderNodeType::Mix, {number}, {number});
        CHECK(graph.getType({mix}) == ShaderValueType::Number);
    }

    TEST_CASE("Shader graph: a number stops at 0 and 1 when it goes only where that makes sense")
    {
        constexpr NumberRange k_share{0.0f, 1.0f};
        constexpr NumberRange k_free{-ShaderGraph::k_largestNumber, ShaderGraph::k_largestNumber};

        ShaderGraph graph;
        const uint32_t number = graph.add({.type = ShaderNodeType::Number, .number = 3.0f});
        const uint32_t other = graph.add({.type = ShaderNodeType::Number});
        const uint32_t mix = graph.add({.type = ShaderNodeType::Mix});
        CHECK(graph.findRange({number}) == k_free);

        graph.join({{number}, {mix, 2}});
        CHECK(graph.findRange({number}) == k_share);
        CHECK(graph.findRange({other}) == k_free);
        CHECK(graph.find(number)->number == 3.0f);

        for(const SurfaceInput input : {SurfaceInput::BaseColor, SurfaceInput::Roughness, SurfaceInput::Metallic, SurfaceInput::Occlusion, SurfaceInput::Subsurface, SurfaceInput::Opacity})
        {
            graph.join({{number}, surface(input)});
            CHECK(graph.findRange({number}) == k_share);
        }

        for(const ShaderEnd input : {surface(SurfaceInput::Glow), surface(SurfaceInput::Normal), ShaderEnd{mix, 0}, ShaderEnd{mix, 1}})
        {
            graph.join({{number}, input});
            CHECK(graph.findRange({number}) == k_free);
            graph.cut(input);
            CHECK(graph.findRange({number}) == k_share);
        }

        for(const ShaderNodeType type : {ShaderNodeType::Multiply, ShaderNodeType::Add})
        {
            const uint32_t box = addMath(graph, type, {other}, {number});
            CHECK(graph.findRange({number}) == k_free);
            graph.remove(box);
            CHECK(graph.findRange({number}) == k_share);
        }
    }

    TEST_CASE("Shader plan: the same boxes and lines share one program")
    {
        ShaderGraph graph = makeMixed();
        const std::string setup = getSetup(graph);

        SUBCASE("other places, values and textures")
        {
            graph.find(1)->place = {500.0f, 20.0f};
            graph.find(1)->texture = AssetReference{{}, "other.png"};
            graph.find(2)->color = {1.0f, 0.0f, 0.0f};
            graph.find(5)->number = 7.0f;
            CHECK(getSetup(graph) == setup);
        }

        SUBCASE("a box that leads nowhere")
        {
            graph.add({.type = ShaderNodeType::Number});
            CHECK(getSetup(graph) == setup);
        }

        SUBCASE("a texture with numbers is read like one with colors")
        {
            graph.find(1)->content = TextureContent::Numbers;
            CHECK(getSetup(graph) == setup);
        }

        SUBCASE("a texture with bumps is read in another way")
        {
            graph.find(1)->content = TextureContent::Normal;
            CHECK(getSetup(graph) != setup);

            ShaderGraph single;
            const uint32_t texture = single.add(makeTexture("wood.png", TextureContent::Color));
            single.join({{texture}, surface(SurfaceInput::BaseColor)});
            const std::string colors = getSetup(single);
            single.find(texture)->content = TextureContent::Normal;
            CHECK(getSetup(single) != colors);
        }

        SUBCASE("a line less")
        {
            graph.cut(surface(SurfaceInput::Glow));
            CHECK(getSetup(graph) != setup);
        }

        SUBCASE("another channel")
        {
            graph.join({{3, 1}, surface(SurfaceInput::Occlusion)});
            CHECK(getSetup(graph) != setup);
        }
    }

    TEST_CASE("Shader plan: A x B is the same as B x A, a mix is not")
    {
        const auto makeSetup = [](ShaderNodeType type, bool isSwapped, bool startsWithColor)
        {
            ShaderGraph graph;
            const ShaderNode color{.type = ShaderNodeType::Color};
            const ShaderNode texture = makeTexture("wood.png", TextureContent::Color);
            const uint32_t first = graph.add(startsWithColor ? color : texture);
            const uint32_t second = graph.add(startsWithColor ? texture : color);
            const uint32_t colorBox = startsWithColor ? first : second;
            const uint32_t textureBox = startsWithColor ? second : first;

            const uint32_t box = isSwapped ? addMath(graph, type, {textureBox}, {colorBox}) : addMath(graph, type, {colorBox}, {textureBox});
            graph.join({{box}, surface(SurfaceInput::BaseColor)});
            return getSetup(graph);
        };

        for(const ShaderNodeType type : {ShaderNodeType::Multiply, ShaderNodeType::Add})
        {
            CHECK(makeSetup(type, false, true) == makeSetup(type, true, true));
            CHECK(makeSetup(type, false, true) == makeSetup(type, true, false));
            CHECK(makeSetup(type, false, true) == makeSetup(type, false, false));
        }

        CHECK(makeSetup(ShaderNodeType::Mix, false, true) == makeSetup(ShaderNodeType::Mix, false, false));
        CHECK(makeSetup(ShaderNodeType::Mix, false, true) != makeSetup(ShaderNodeType::Mix, true, true));
    }

    TEST_CASE("Shader plan: the lists of a plan without a name can be used in a loop")
    {
        const ShaderGraph graph = makeMixed();
        const ShaderPlan plan(graph);
        std::vector<uint32_t> values;
        std::vector<uint32_t> steps;

        for(const uint32_t id : ShaderPlan(graph).getValueNodes())
            values.push_back(id);

        for(const ShaderStep& step : ShaderPlan(graph).getSteps())
            steps.push_back(step.node);

        CHECK(values.size() == 5);
        CHECK(values == plan.getValueNodes());
        CHECK(std::ranges::equal(steps, plan.getSteps(), {}, {}, &ShaderStep::node));
    }

    TEST_CASE("Shader file: boxes and lines are saved in the material")
    {
        const TestFolder folder;
        const std::filesystem::path path = folder.getPath() / "Stone.vlxmaterial";

        MaterialFile material;
        material.roughness = 0.3f;
        material.shader = makeMixed();
        material.shader->find(1)->place = {-240.0f, 36.0f};
        material.shader->find(ShaderGraph::k_surface)->place = {12.0f, -8.0f};
        REQUIRE(saveMaterial(path, material));

        MaterialFile loaded;
        REQUIRE(loadMaterial(path, loaded));
        CHECK(loaded == material);
        CHECK(loaded.getTextures().size() == 3);

        MaterialFile normal;
        REQUIRE(saveMaterial(path, normal));
        std::ifstream file(path);
        const std::string text(std::istreambuf_iterator<char>(file), {});
        CHECK(text.find("nodes") == std::string::npos);
        REQUIRE(loadMaterial(path, loaded));
        CHECK_FALSE(loaded.shader);
    }

    TEST_CASE("Shader file: wrong lines are left out, unknown boxes are an error")
    {
        const TestFolder folder;
        MaterialFile loaded;

        const std::filesystem::path wrongLines = folder.write("lines.vlxmaterial", R"({"formatVersion": 1,
            "nodes": [{"id": 1, "type": "multiply"}, {"id": 2, "type": "add"}, {"id": 3, "type": "color"}],
            "lines": [{"from": "1.result", "to": "2.a"}, {"from": "2.result", "to": "1.a"}, {"from": "3.color", "to": "surface.roughness"},
                {"from": "9.color", "to": "surface.baseColor"}, {"from": "nothing", "to": "surface.baseColor"}, {"from": "3.color", "to": "surface.baseColor"}]})");

        REQUIRE(loadMaterial(wrongLines, loaded));
        REQUIRE(loaded.shader);
        CHECK(loaded.shader->getNodes().size() == 4);
        CHECK(loaded.shader->getLines().size() == 2);
        CHECK(loaded.shader->findSource({2, 0}) == ShaderEnd{1});
        CHECK(loaded.shader->findSource(surface(SurfaceInput::BaseColor)) == ShaderEnd{3});

        CHECK_FALSE(loadMaterial(folder.write("unknown.vlxmaterial", R"({"formatVersion": 1, "nodes": [{"id": 1, "type": "magic"}]})"), loaded));
        CHECK_FALSE(loadMaterial(folder.write("twice.vlxmaterial", R"({"formatVersion": 1, "nodes": [{"id": 1, "type": "add"}, {"id": 1, "type": "add"}]})"), loaded));
    }

    TEST_CASE("Shader cache: only a program that still fits is used again")
    {
        const TestFolder folder;
        const ShaderCache cache(folder.getPath());
        const std::vector<uint32_t> code{1, 2, 3};

        CHECK_FALSE(cache.load("setup", "pass", 5));
        REQUIRE(cache.save("setup", "pass", 5, code));
        CHECK(cache.load("setup", "pass", 5) == code);
        CHECK_FALSE(cache.load("setup", "pass", 6));
        CHECK_FALSE(cache.load("other", "pass", 5));
        CHECK_FALSE(cache.load("setup", "other", 5));

        CHECK(cache.removeOutdated() == 0);
        const std::filesystem::path file = std::filesystem::directory_iterator(folder.getPath() / "shaders")->path();

        const TestFolder otherFolder;
        const ShaderCache otherCache(otherFolder.getPath());
        REQUIRE(otherCache.save("other", "pass", 5, code));
        const std::filesystem::path otherFile = std::filesystem::directory_iterator(otherFolder.getPath() / "shaders")->path();
        std::filesystem::copy_file(file, otherFile, std::filesystem::copy_options::overwrite_existing);
        CHECK_FALSE(otherCache.load("other", "pass", 5));

        std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now() - std::chrono::days(40));
        CHECK(cache.removeOutdated() == 1);
        CHECK_FALSE(cache.load("setup", "pass", 5));
    }

    TEST_CASE("Shader writer: every box has its line")
    {
        const ShaderPlan plan(makeMixed());
        const ShaderWriter writer(plan);
        const std::string& text = writer.getText();

        std::vector<bool> found(plan.getSteps().size());
        std::istringstream lines(text);
        std::string content;

        for(uint32_t line = 1; std::getline(lines, content); ++line)
        {
            const std::optional<uint32_t> step = writer.findStep(line);

            if(!step)
                continue;

            found.at(*step) = true;
            const bool isSurface = plan.getSteps()[*step].type == ShaderNodeType::Surface;
            CHECK(content.find(isSurface ? "    inputs." : std::format(" box{} =", *step)) != std::string::npos);
        }

        CHECK(text.find(" = mixBoxes(") != std::string::npos);
        CHECK(std::ranges::count(found, true) == 9);
        CHECK_FALSE(writer.findStep(0));
        CHECK_FALSE(writer.findStep(1));
        CHECK_FALSE(writer.findStep(1000));

        ShaderGraph changed = makeMixed();
        changed.find(2)->color = {0.9f, 0.8f, 0.7f};
        changed.find(5)->number = 0.75f;
        CHECK(ShaderWriter(ShaderPlan(changed)).getText() == text);
    }

    TEST_CASE("Shader compiler: all boxes become a program that is kept")
    {
        constexpr uint32_t k_spirvStart = 0x07230203;

        const TestFolder folder;
        const ShaderCompiler compiler(VLX_TESTS_SHADER_SOURCES);
        const ShaderCache cache(folder.getPath());

        const ShaderPlan plan(makeMixed());
        const CompiledMaterial compiled = MaterialCompiler::compileNow(compiler, cache, plan);
        INFO(compiled.log);
        REQUIRE(compiled.program);
        REQUIRE_FALSE(compiled.program->preview.empty());
        CHECK(compiled.program->preview.getCode().front() == k_spirvStart);
        CHECK(compiled.program->setup == plan.getSetup());
        CHECK(compiled.program->valueCount == plan.getValueNodes().size());
        CHECK_FALSE(compiled.cached);

        const CompiledMaterial again = MaterialCompiler::compileNow(compiler, cache, plan);
        REQUIRE(again.program);
        CHECK(again.cached);
        CHECK(again.program->preview == compiled.program->preview);
        CHECK(again.program->valueCount == compiled.program->valueCount);

        const CompiledMaterial empty = MaterialCompiler::compileNow(compiler, cache, ShaderPlan(ShaderGraph()));
        INFO(empty.log);
        CHECK(empty.program);

        ShaderGraph grey;
        const uint32_t color = grey.add({.type = ShaderNodeType::Color});
        const uint32_t number = grey.add({.type = ShaderNodeType::Number});
        grey.join({{addMath(grey, ShaderNodeType::Mix, {color}, {number})}, surface(SurfaceInput::BaseColor)});
        const CompiledMaterial mixed = MaterialCompiler::compileNow(compiler, cache, ShaderPlan(grey));
        INFO(mixed.log);
        CHECK(mixed.program);
    }

    TEST_CASE("Shader compiler: an error names the line of the box")
    {
        const ShaderCompiler compiler(VLX_TESTS_SHADER_SOURCES);

        const editor::CompiledShader broken = compiler.compile(k_previewShader,
            "MaterialInputs loadMaterialInputs(MaterialData material, vec2 uv)\n{\n    MaterialInputs inputs = makePlainInputs(material);\n    float box0 = missing;\n    return inputs;\n}\n");

        CHECK(broken.code.empty());
        CHECK(broken.materialLine == 4);
        CHECK(broken.error.find("missing") != std::string::npos);
        CHECK(broken.log.find(broken.error) != std::string::npos);

        const editor::CompiledShader nothing = compiler.compile("nothing.frag", "");
        CHECK(nothing.code.empty());
        CHECK(nothing.error.find("nothing.frag") != std::string::npos);
        CHECK_FALSE(nothing.materialLine);
    }

    TEST_CASE("Shader compiler: changed shader files make a new program")
    {
        const TestFolder folder;
        const std::filesystem::path main = folder.write("main.frag", "#include \"part.glsl\"\n");
        const std::filesystem::path part = folder.write("part.glsl", "float a;\n");

        const ShaderCompiler compiler(folder.getPath());
        const uint64_t content = compiler.readContent("main.frag", "box");
        CHECK(compiler.readContent("main.frag", "box") == content);
        CHECK(compiler.readContent("main.frag", "other box") != content);

        folder.write("part.glsl", "float b;\n");
        CHECK(compiler.readContent("main.frag", "box") != content);
    }

    TEST_CASE("Material shader: the ball follows values at once and lines after compiling")
    {
        const TestFolder folder;
        core::ThreadPool threadPool(2);
        MaterialCompiler compiler(threadPool, VLX_TESTS_SHADER_SOURCES);
        MaterialShader shader(compiler);

        MaterialFile material;
        material.shader.emplace();
        const uint32_t color = material.shader->add({.type = ShaderNodeType::Color, .color = {1.0f, 0.0f, 0.0f}});
        material.shader->join({{color}, surface(SurfaceInput::BaseColor)});

        CHECK(shader.getState(*material.shader) == MaterialShader::State::Changed);
        CHECK_FALSE(shader.makeShown(material).shader);
        CHECK_FALSE(shader.update());

        shader.compile(*material.shader, folder.getPath());
        CHECK(shader.getState(*material.shader) == MaterialShader::State::Compiling);

        const auto finish = [&]
        {
            compiler.update();
            return shader.update();
        };

        REQUIRE(waitFor(finish));
        REQUIRE(shader.getProgram());
        CHECK(shader.getState(*material.shader) == MaterialShader::State::Compiled);
        CHECK(shader.makeShown(material) == material);
        CHECK_FALSE(shader.update());

        material.shader->find(color)->color = {0.0f, 1.0f, 0.0f};
        CHECK(shader.getState(*material.shader) == MaterialShader::State::Compiled);
        CHECK(shader.makeShown(material) == material);

        const ShaderGraph compiled = *material.shader;
        const uint32_t number = material.shader->add({.type = ShaderNodeType::Number});
        material.shader->join({{number}, surface(SurfaceInput::Roughness)});
        material.shader->find(color)->color = {0.0f, 0.0f, 1.0f};
        CHECK(shader.getState(*material.shader) == MaterialShader::State::Changed);

        const MaterialFile shown = shader.makeShown(material);
        REQUIRE(shown.shader);
        CHECK(getSetup(*shown.shader) == shader.getProgram()->setup);
        CHECK(shown.shader->find(color)->color == math::Vec3(0.0f, 0.0f, 1.0f));

        shader.compile(*material.shader, folder.getPath());
        REQUIRE(waitFor(finish));
        CHECK(shader.makeShown(material) == material);

        shader.reset();
        CHECK_FALSE(shader.getProgram());
        CHECK_FALSE(shader.makeShown(material).shader);
    }

    TEST_CASE("Material shader: after an error the last look stays")
    {
        const TestFolder folder;
        std::filesystem::copy(VLX_TESTS_SHADER_SOURCES, folder.getPath() / "sources");

        core::ThreadPool threadPool(2);
        MaterialCompiler compiler(threadPool, folder.getPath() / "sources");
        MaterialShader shader(compiler);

        const auto finish = [&]
        {
            compiler.update();
            return shader.update();
        };

        ShaderGraph good;
        const uint32_t number = good.add({.type = ShaderNodeType::Number});
        good.join({{number}, surface(SurfaceInput::Roughness)});
        shader.compile(good, folder.getPath());
        REQUIRE(waitFor(finish));
        const auto program = shader.getProgram();
        REQUIRE(program);

        folder.write("sources/material_boxes.glsl", "MaterialInputs makePlainInputs(MaterialData material) { MaterialInputs inputs; return inputs; }\n");

        ShaderGraph bad = good;
        const uint32_t color = bad.add({.type = ShaderNodeType::Color});
        bad.join({{color}, surface(SurfaceInput::BaseColor)});
        shader.compile(bad, folder.getPath());
        REQUIRE(waitFor(finish));

        CHECK(shader.getState(bad) == MaterialShader::State::Failed);
        CHECK(shader.getState(good) == MaterialShader::State::Compiled);
        CHECK(shader.getProgram() == program);
        CHECK_FALSE(shader.getError().empty());
        CHECK_FALSE(shader.update());

        folder.write("sources/material_boxes.glsl", "#error broken\n");
        shader.compile(bad, folder.getPath());
        CHECK(shader.getState(bad) == MaterialShader::State::Compiling);
        CHECK(shader.getError().empty());
    }

    TEST_CASE("Material compiler: one setup is compiled once, setups that nobody wants are dropped")
    {
        const TestFolder folder;
        core::ThreadPool threadPool(2);
        MaterialCompiler compiler(threadPool, VLX_TESTS_SHADER_SOURCES);

        ShaderGraph graph;
        const auto first = compiler.compile(graph, folder.getPath());
        CHECK(compiler.compile(graph, folder.getPath()) == first);
        compiler.update();
        CHECK(compiler.compile(graph, folder.getPath()) == first);

        const uint32_t color = graph.add({.type = ShaderNodeType::Color});
        graph.join({{color}, surface(SurfaceInput::BaseColor)});
        compiler.compile(graph, folder.getPath());

        const uint32_t number = graph.add({.type = ShaderNodeType::Number});
        graph.join({{number}, surface(SurfaceInput::Roughness)});
        const auto newest = compiler.compile(graph, folder.getPath());

        REQUIRE(waitFor([&]
        {
            compiler.update();
            return newest->getResult().has_value();
        }));

        CHECK(first->getResult());
        CHECK(newest->getResult()->program);
        CHECK(std::distance(std::filesystem::directory_iterator(folder.getPath() / "shaders"), {}) == 2);
    }

    TEST_CASE("Material compiler: the setup that was asked for last comes first")
    {
        const TestFolder folder;
        core::ThreadPool threadPool(2);
        MaterialCompiler compiler(threadPool, VLX_TESTS_SHADER_SOURCES);

        ShaderGraph graph;
        const uint32_t color = graph.add({.type = ShaderNodeType::Color});
        graph.join({{color}, surface(SurfaceInput::BaseColor)});
        const auto older = compiler.compile(graph, folder.getPath());

        const uint32_t number = graph.add({.type = ShaderNodeType::Number});
        graph.join({{number}, surface(SurfaceInput::Roughness)});
        const auto newer = compiler.compile(graph, folder.getPath());

        REQUIRE(waitFor([&]
        {
            compiler.update();
            return older->getResult() || newer->getResult();
        }));

        CHECK(newer->getResult());
        CHECK_FALSE(older->getResult());
    }

    TEST_CASE("Make shader: a plain material gets one color")
    {
        MaterialFile material;
        material.color = {0.2f, 0.4f, 0.6f, 1.0f};
        const ShaderGraph graph = editor::makeShader(material);

        REQUIRE(graph.getNodes().size() == 2);
        CHECK(graph.getNodes().back().color == math::Vec3(0.2f, 0.4f, 0.6f));
        CHECK(graph.getLines() == std::vector<ShaderLine>{{{graph.getNodes().back().id}, surface(SurfaceInput::BaseColor)}});
    }

    TEST_CASE("Make shader: textures go straight in when nothing changes them")
    {
        MaterialFile material;
        material.roughness = 1.0f;
        material.metallic = 1.0f;
        material.baseColorTexture = AssetReference{{}, "color.png"};
        material.normalTexture = AssetReference{{}, "normal.png"};
        material.occlusionRoughnessMetalTexture = AssetReference{{}, "orm.png"};
        const ShaderGraph graph = editor::makeShader(material);

        CHECK(graph.getNodes().size() == 4);

        const auto check = [&graph](SurfaceInput input, const std::string& path, uint32_t pin, TextureContent content)
        {
            const std::optional<ShaderEnd> source = graph.findSource(surface(input));
            REQUIRE(source);
            CHECK(source->pin == pin);
            CHECK(graph.find(source->node)->texture == AssetReference{{}, path});
            CHECK(graph.find(source->node)->content == content);
        };

        check(SurfaceInput::BaseColor, "color.png", 0, TextureContent::Color);
        check(SurfaceInput::Normal, "normal.png", 0, TextureContent::Normal);
        check(SurfaceInput::Occlusion, "orm.png", 1, TextureContent::Numbers);
        check(SurfaceInput::Roughness, "orm.png", 2, TextureContent::Numbers);
        check(SurfaceInput::Metallic, "orm.png", 3, TextureContent::Numbers);
        CHECK_FALSE(graph.isJoined(SurfaceInput::Glow));
    }

    TEST_CASE("Make shader: colors and numbers become boxes of their own")
    {
        MaterialFile material;
        material.color = {0.5f, 1.0f, 1.0f, 1.0f};
        material.roughness = 0.7f;
        material.metallic = 0.0f;
        material.occlusion = 0.4f;
        material.glow = {0.0f, 4.0f, 2.0f};
        material.baseColorTexture = AssetReference{{}, "color.png"};
        material.glowTexture = AssetReference{{}, "glow.png"};
        material.roughnessTexture = AssetReference{{}, "roughness.png"};
        material.occlusionRoughnessMetalTexture = AssetReference{{}, "orm.png"};
        const ShaderGraph graph = editor::makeShader(material);

        const auto findInput = [&graph](const ShaderEnd& input) -> const ShaderNode&
        {
            const std::optional<ShaderEnd> source = graph.findSource(input);
            REQUIRE(source);
            return *graph.find(source->node);
        };

        const ShaderNode& color = findInput(surface(SurfaceInput::BaseColor));
        CHECK(color.type == ShaderNodeType::Multiply);
        CHECK(findInput({color.id, 0}).color == math::Vec3(0.5f, 1.0f, 1.0f));
        CHECK(findInput({color.id, 1}).texture == material.baseColorTexture);

        const ShaderNode& roughness = findInput(surface(SurfaceInput::Roughness));
        CHECK(roughness.type == ShaderNodeType::Multiply);
        CHECK(findInput({roughness.id, 0}).number == 0.7f);
        CHECK(findInput({roughness.id, 1}).texture == material.roughnessTexture);
        CHECK(graph.findSource({roughness.id, 1})->pin == 2);

        CHECK_FALSE(graph.isJoined(SurfaceInput::Metallic));

        const ShaderNode& occlusion = findInput(surface(SurfaceInput::Occlusion));
        CHECK(occlusion.type == ShaderNodeType::Mix);
        CHECK(findInput({occlusion.id, 0}).number == 1.0f);
        CHECK(findInput({occlusion.id, 1}).texture == material.occlusionRoughnessMetalTexture);
        CHECK(graph.findSource({occlusion.id, 1})->pin == 1);
        CHECK(findInput({occlusion.id, 2}).number == 0.4f);

        const ShaderNode& glow = findInput(surface(SurfaceInput::Glow));
        CHECK(findInput({glow.id, 0}).number == 4.0f);
        const ShaderNode& glowColor = findInput({glow.id, 1});
        CHECK(findInput({glowColor.id, 0}).color == math::Vec3(0.0f, 1.0f, 0.5f));
        CHECK(findInput({glowColor.id, 1}).texture == material.glowTexture);

        for(const ShaderLine& line : graph.getLines())
        {
            CHECK(graph.check(line) == LineProblem::None);
            CHECK(graph.find(line.from.node)->place.x < graph.find(line.to.node)->place.x);
        }

        CHECK(findInput({color.id, 0}).place.y == color.place.y);
        CHECK(findInput({glow.id, 0}).place.y >= glow.place.y);
        CHECK(findInput({glowColor.id, 0}).place.y == glowColor.place.y);

        const auto getSize = [](const ShaderNode& node)
        {
            const ShaderNodeKind& kind = ShaderNodeKind::get(node.type);
            return math::Vec2(editor::getBoxWidth(node.type), ui::NodeView::getBoxHeight(std::max(kind.inputs.size(), kind.outputs.size())));
        };

        for(const ShaderNode& a : graph.getNodes())
        {
            for(const ShaderNode& b : graph.getNodes())
            {
                const math::Vec2 endA = a.place + getSize(a);
                const math::Vec2 endB = b.place + getSize(b);
                CHECK((a.id == b.id || a.place.x >= endB.x || b.place.x >= endA.x || a.place.y >= endB.y || b.place.y >= endA.y));
            }
        }
    }

    TEST_CASE("Texture content: the name tells what is inside")
    {
        const auto guess = [](const char* name) { return editor::guessTextureContent(name); };

        for(const char* name : {"Wood_Normal.png", "T_Wood_N.tga", "wood_nrm_2k.png", "WoodNormal.png", "Metallic_Normal.png", "N_Wood.png"})
            CHECK_MESSAGE(guess(name) == TextureContent::Normal, name);

        for(const char* name : {"wood_roughness.png", "WoodORM.png", "Leaves_Mask.png", "T_Wood_AO.tga", "Bricks_Specular.dds", "wood_metallic_4k.png"})
            CHECK_MESSAGE(guess(name) == TextureContent::Numbers, name);

        for(const char* name : {"wood.png", "Wood_BaseColor.png", "Mask_Albedo.png", "Lamp_Emissive.png", "Stone.png", "Corner.png", "123.png"})
            CHECK_MESSAGE(guess(name) == TextureContent::Color, name);
    }
} //namespace vlx::tests
