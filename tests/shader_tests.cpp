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
#include "engine/material_clock.hpp"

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
    using engine::assets::MoveTextureInput;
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
    using engine::assets::TextureInput;
    using engine::assets::TextureOutput;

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

    static ShaderGraph makeDissolve()
    {
        ShaderGraph graph;
        const uint32_t stone = graph.add(makeTexture("stone.png", TextureContent::Color));
        const uint32_t noise = graph.add({.type = ShaderNodeType::Noise});
        const uint32_t edge = addMath(graph, ShaderNodeType::Multiply, {noise}, {stone});
        graph.join({{stone}, surface(SurfaceInput::BaseColor)});
        graph.join({{edge}, surface(SurfaceInput::Glow)});
        graph.join({{noise}, surface(SurfaceInput::CutOut)});
        return graph;
    }

    static std::string getSetup(const ShaderGraph& graph)
    {
        return ShaderPlan(graph).getSetup();
    }

    TEST_CASE("Shader graph: every name is there only once, and only for a value that somebody chooses")
    {
        ShaderGraph graph;
        const uint32_t color = graph.add({.type = ShaderNodeType::Color});
        const uint32_t number = graph.add({.type = ShaderNodeType::Number});
        const uint32_t sum = graph.add({.type = ShaderNodeType::Add});

        graph.setName(color, "  Fire color ");
        CHECK(graph.find(color)->name == "Fire color");

        graph.setName(number, "Fire color");
        CHECK(graph.find(number)->name == "Fire color 2");
        graph.setName(number, "Fire color 2");
        CHECK(graph.find(number)->name == "Fire color 2");

        const uint32_t texture = graph.add({.type = ShaderNodeType::Texture, .name = "Fire color"});
        CHECK(graph.find(texture)->name == "Fire color 3");

        graph.setName(sum, "Sum");
        graph.setName(ShaderGraph::k_surface, "Stone");
        graph.setName(99, "Nobody");
        CHECK(graph.find(sum)->name.empty());
        CHECK(graph.find(ShaderGraph::k_surface)->name.empty());

        graph.setName(color, " ");
        graph.setName(number, "");
        CHECK(graph.find(color)->name.empty());
        CHECK(graph.find(number)->name.empty());

        graph.setName(number, "Fire color");
        CHECK(graph.find(number)->name == "Fire color");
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
        CHECK(graph.check({{number}, surface(SurfaceInput::CutOut)}) == LineProblem::None);
        CHECK(graph.check({{color}, surface(SurfaceInput::CutOut)}) == LineProblem::ColorIntoNumber);
        CHECK(graph.check({{number, 1}, surface(SurfaceInput::Roughness)}) == LineProblem::Unknown);
        CHECK(graph.check({{number}, {99, 0}}) == LineProblem::Unknown);

        graph.join({{first}, {second, 0}});
        CHECK(graph.check({{second}, {first, 0}}) == LineProblem::Circle);
        CHECK(graph.check({{first}, {first, 1}}) == LineProblem::Circle);

        graph.join({{second}, surface(SurfaceInput::Roughness)});
        CHECK(graph.check({{number}, {first, 0}}) == LineProblem::None);
        CHECK(graph.check({{color}, {first, 0}}) == LineProblem::ColorIntoNumber);
    }

    static ShaderEnd place(uint32_t texture)
    {
        return {texture, static_cast<uint32_t>(TextureInput::Place)};
    }

    static ShaderGraph makeMoving(TextureContent content)
    {
        ShaderGraph graph;
        const uint32_t time = graph.add({.type = ShaderNodeType::Time});
        const uint32_t move = graph.add({.type = ShaderNodeType::MoveTexture});
        const uint32_t texture = graph.add(makeTexture("water.png", content));

        graph.join({{time, 0}, {move, static_cast<uint32_t>(MoveTextureInput::Sideways)}});
        graph.join({{time, 1}, {move, static_cast<uint32_t>(MoveTextureInput::UpAndDown)}});
        graph.join({{move}, place(texture)});
        graph.join({{texture}, surface(content == TextureContent::Normal ? SurfaceInput::Normal : SurfaceInput::BaseColor)});
        graph.join({{time, 1}, surface(SurfaceInput::Glow)});
        return graph;
    }

    TEST_CASE("Shader graph: a place fits only into a place")
    {
        ShaderGraph graph;
        const uint32_t texture = graph.add(makeTexture("water.png", TextureContent::Color));
        const uint32_t move = graph.add({.type = ShaderNodeType::MoveTexture});
        const uint32_t time = graph.add({.type = ShaderNodeType::Time});
        const uint32_t product = graph.add({.type = ShaderNodeType::Multiply});

        CHECK(graph.check({{move}, place(texture)}) == LineProblem::None);
        CHECK(graph.check({{time}, {move, 0}}) == LineProblem::None);
        CHECK(graph.check({{time, 1}, surface(SurfaceInput::Glow)}) == LineProblem::None);
        CHECK(graph.check({{time}, place(texture)}) == LineProblem::NeedsPlace);
        CHECK(graph.check({{product}, place(texture)}) == LineProblem::NeedsPlace);
        CHECK(graph.check({{move}, {product, 0}}) == LineProblem::PlaceIntoOther);
        CHECK(graph.check({{move}, {move, 0}}) == LineProblem::Circle);
        CHECK(graph.check({{move}, surface(SurfaceInput::BaseColor)}) == LineProblem::PlaceIntoOther);
        CHECK(graph.check({{move}, surface(SurfaceInput::Roughness)}) == LineProblem::PlaceIntoOther);

        graph.join({{move}, place(texture)});
        CHECK(graph.getType({move}) == ShaderValueType::Place);
        CHECK(graph.check({{texture, 1}, {move, 0}}) == LineProblem::Circle);
        CHECK(graph.check({{texture}, {product, 0}}) == LineProblem::None);
        CHECK(graph.check({{texture}, surface(SurfaceInput::Roughness)}) == LineProblem::ColorIntoNumber);
    }

    TEST_CASE("Shader graph: how much bigger a moved texture can get")
    {
        ShaderGraph graph;
        const uint32_t texture = graph.add(makeTexture("water.png", TextureContent::Color));
        const uint32_t move = graph.add({.type = ShaderNodeType::MoveTexture});
        const uint32_t number = graph.add({.type = ShaderNodeType::Number, .number = -0.25f});
        const uint32_t time = graph.add({.type = ShaderNodeType::Time});
        const ShaderEnd repeat{move, static_cast<uint32_t>(MoveTextureInput::Repeat)};
        CHECK(graph.findSmallestRepeat(texture) == 1.0f);

        graph.join({{move}, place(texture)});
        CHECK(graph.findSmallestRepeat(texture) == 1.0f);

        graph.find(move)->setInputNumber(repeat.pin, -0.5f);
        CHECK(graph.findSmallestRepeat(texture) == 0.5f);

        graph.join({{number}, repeat});
        CHECK(graph.findSmallestRepeat(texture) == 0.25f);

        graph.join({{time, 1}, repeat});
        CHECK(graph.findSmallestRepeat(texture) == 0.0f);
    }

    TEST_CASE("Shader plan: an empty place is no value, time counts only when it is used")
    {
        ShaderGraph graph;
        const uint32_t texture = graph.add(makeTexture("water.png", TextureContent::Color));
        const uint32_t time = graph.add({.type = ShaderNodeType::Time});
        graph.join({{texture}, surface(SurfaceInput::BaseColor)});

        const ShaderPlan still(graph);
        CHECK(still.getValues() == std::vector<ShaderPlan::Value>{{texture, std::nullopt}});
        CHECK_FALSE(still.usesTime());

        graph.join({{time, 1}, surface(SurfaceInput::Roughness)});
        const ShaderPlan moving(graph);
        CHECK(moving.getValues().size() == 2);
        CHECK(moving.usesTime());
        CHECK(moving.getSetup() != still.getSetup());

        const ShaderPlan plan(makeMoving(TextureContent::Color));
        CHECK(plan.usesTime());
        CHECK(plan.getValues() == std::vector<ShaderPlan::Value>{{1, 0}, {2, 2}, {3, std::nullopt}});
    }

    TEST_CASE("Shader plan: every input knows the boxes that lead into it")
    {
        ShaderGraph graph = makeDissolve();
        const ShaderPlan plan(graph);
        REQUIRE(plan.getSteps().size() == 4);

        const auto findTypes = [&plan](SurfaceInput input)
        {
            std::vector<ShaderNodeType> types;

            for(const uint32_t step : plan.findSteps(input))
                types.push_back(plan.getSteps()[step].type);

            return types;
        };

        CHECK(findTypes(SurfaceInput::BaseColor) == std::vector{ShaderNodeType::Texture});
        CHECK(findTypes(SurfaceInput::CutOut) == std::vector{ShaderNodeType::Noise});
        CHECK(findTypes(SurfaceInput::Glow).size() == 3);
        CHECK(findTypes(SurfaceInput::Glow).back() == ShaderNodeType::Multiply);
        CHECK(findTypes(SurfaceInput::Roughness).empty());
        CHECK(plan.isJoined(SurfaceInput::CutOut));
        CHECK_FALSE(plan.isJoined(SurfaceInput::Roughness));

        const uint32_t time = graph.add({.type = ShaderNodeType::Time});
        graph.join({{time}, surface(SurfaceInput::Roughness)});
        CHECK(ShaderPlan(graph).usesTime(SurfaceInput::Roughness));
        CHECK_FALSE(ShaderPlan(graph).usesTime(SurfaceInput::CutOut));

        graph.join({{time}, surface(SurfaceInput::CutOut)});
        CHECK(ShaderPlan(graph).usesTime(SurfaceInput::CutOut));
    }

    TEST_CASE("Shader graph: only a texture whose alpha goes straight into the cut-out keeps its holes when it gets small")
    {
        ShaderGraph graph;
        const uint32_t leaf = graph.add(makeTexture("leaf.png", TextureContent::Color));
        CHECK_FALSE(graph.findCutOutTexture());

        graph.join({{leaf, static_cast<uint32_t>(TextureOutput::Red)}, surface(SurfaceInput::CutOut)});
        CHECK_FALSE(graph.findCutOutTexture());

        const ShaderEnd alpha{leaf, static_cast<uint32_t>(TextureOutput::Alpha)};
        graph.join({alpha, surface(SurfaceInput::CutOut)});
        CHECK(graph.findCutOutTexture() == leaf);

        const uint32_t half = graph.add({.type = ShaderNodeType::Multiply});
        graph.join({alpha, {half, 0}});
        graph.join({{half}, surface(SurfaceInput::CutOut)});
        CHECK_FALSE(graph.findCutOutTexture());
    }

    TEST_CASE("Material clock: starts again before it gets inexact")
    {
        engine::MaterialClock clock;
        CHECK(clock.getTime() == 0.0f);

        clock.advance(engine::MaterialClock::k_loop - 0.5f);
        CHECK(clock.getTime() == engine::MaterialClock::k_loop - 0.5f);

        clock.advance(0.75f);
        CHECK(clock.getTime() == 0.25f);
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

    static ShaderGraph makeHologram()
    {
        ShaderGraph graph;
        const uint32_t time = graph.add({.type = ShaderNodeType::Time});
        const uint32_t move = graph.add({.type = ShaderNodeType::MoveTexture});
        const uint32_t noise = graph.add({.type = ShaderNodeType::Noise});
        const uint32_t edge = graph.add({.type = ShaderNodeType::EdgeGlow});

        graph.join({{time}, {move, static_cast<uint32_t>(MoveTextureInput::UpAndDown)}});
        graph.join({{move}, {noise, 1}});
        graph.join({{noise}, surface(SurfaceInput::BaseColor)});
        graph.join({{edge}, surface(SurfaceInput::Glow)});
        return graph;
    }

    TEST_CASE("Shader graph: a number goes as far as the widest of its inputs")
    {
        ShaderGraph graph;
        const uint32_t number = graph.add({.type = ShaderNodeType::Number});
        const uint32_t noise = graph.add({.type = ShaderNodeType::Noise});
        const uint32_t edge = graph.add({.type = ShaderNodeType::EdgeGlow});

        graph.join({{number}, {noise, 0}});
        CHECK(graph.findRange({number}) == NumberRange{0.01f, 100.0f});

        graph.join({{number}, {edge, 0}});
        CHECK(graph.findRange({number}) == NumberRange{0.0f, 100.0f});

        graph.cut({noise, 0});
        graph.join({{number}, surface(SurfaceInput::Roughness)});
        CHECK(graph.findRange({number}) == NumberRange{0.0f, 100.0f});

        graph.join({{number}, surface(SurfaceInput::Glow)});
        CHECK(graph.findRange({number}) == NumberRange{-ShaderGraph::k_largestNumber, ShaderGraph::k_largestNumber});
    }

    TEST_CASE("Shader graph: noise takes a place and gives a number")
    {
        ShaderGraph graph;
        const uint32_t noise = graph.add({.type = ShaderNodeType::Noise});
        const uint32_t edge = graph.add({.type = ShaderNodeType::EdgeGlow});
        const uint32_t move = graph.add({.type = ShaderNodeType::MoveTexture});
        const uint32_t color = graph.add({.type = ShaderNodeType::Color});

        CHECK(graph.getType({noise}) == ShaderValueType::Number);
        CHECK(graph.getType({edge}) == ShaderValueType::Number);
        CHECK(graph.check({{move}, {noise, 1}}) == LineProblem::None);
        CHECK(graph.check({{edge}, {noise, 1}}) == LineProblem::NeedsPlace);
        CHECK(graph.check({{move}, {edge, 0}}) == LineProblem::PlaceIntoOther);
        CHECK(graph.check({{color}, {edge, 0}}) == LineProblem::ColorIntoNumber);
        CHECK(graph.check({{edge}, {noise, 0}}) == LineProblem::None);
        CHECK(graph.check({{noise}, surface(SurfaceInput::Roughness)}) == LineProblem::None);
        CHECK(graph.check({{edge}, surface(SurfaceInput::Glow)}) == LineProblem::None);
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

        SUBCASE("names")
        {
            graph.setName(1, "Stone");
            graph.setName(5, "Strength");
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
        std::vector<ShaderPlan::Value> values;
        std::vector<uint32_t> steps;

        for(const ShaderPlan::Value& value : ShaderPlan(graph).getValues())
            values.push_back(value);

        for(const ShaderStep& step : ShaderPlan(graph).getSteps())
            steps.push_back(step.node);

        CHECK(values.size() == 5);
        CHECK(values == plan.getValues());
        CHECK(std::ranges::equal(steps, plan.getSteps(), {}, {}, &ShaderStep::node));
    }

    TEST_CASE("Shader graph: an empty input has a number that can be changed")
    {
        ShaderNode mix{.type = ShaderNodeType::Mix};
        CHECK(mix.getInputNumber(0) == 0.0f);
        CHECK(mix.getInputNumber(1) == 1.0f);
        CHECK(mix.getInputNumber(2) == 0.5f);

        mix.setInputNumber(0, -7.0f);
        mix.setInputNumber(2, 3.0f);
        CHECK(mix.getInputNumber(0) == -7.0f);
        CHECK(mix.getInputNumber(1) == 1.0f);
        CHECK(mix.getInputNumber(2) == 1.0f);

        mix.setInputNumber(0, 0.0f);
        mix.setInputNumber(2, 0.5f);
        CHECK(mix == ShaderNode{.type = ShaderNodeType::Mix});
    }

    TEST_CASE("Shader plan: an empty input is a value of its own, also when A and B change places")
    {
        const auto makePlan = [](uint32_t emptyInput)
        {
            ShaderGraph graph;
            const uint32_t texture = graph.add(makeTexture("wood.png", TextureContent::Color));
            const uint32_t product = graph.add({.type = ShaderNodeType::Multiply});
            graph.join({{texture}, {product, 1 - emptyInput}});
            graph.join({{product}, surface(SurfaceInput::BaseColor)});

            const ShaderPlan plan(graph);
            CHECK(plan.getValues() == std::vector<ShaderPlan::Value>{{texture, std::nullopt}, {product, emptyInput}});
            return plan;
        };

        const ShaderPlan first = makePlan(0);
        const ShaderPlan second = makePlan(1);
        CHECK(first.getSetup() == second.getSetup());
        CHECK(ShaderWriter(first).getText() == ShaderWriter(second).getText());
        CHECK(ShaderWriter(first).getText().find("vec3(readNumber(loadBoxValue(material, 1))) * box0.rgb") != std::string::npos);

        ShaderGraph graph;
        const uint32_t mix = graph.add({.type = ShaderNodeType::Mix});
        graph.join({{mix}, surface(SurfaceInput::Roughness)});
        const std::string text = ShaderWriter(ShaderPlan(graph)).getText();
        CHECK(ShaderPlan(graph).getValues() == std::vector<ShaderPlan::Value>{{mix, 0}, {mix, 1}, {mix, 2}});

        graph.find(mix)->setInputNumber(1, 0.25f);
        CHECK(ShaderWriter(ShaderPlan(graph)).getText() == text);
    }

    TEST_CASE("Shader file: boxes and lines are saved in the material")
    {
        const TestFolder folder;
        const std::filesystem::path path = folder.getPath() / "Stone.vlxmaterial";

        MaterialFile material;
        material.roughness = 0.3f;
        material.shader = makeMixed();
        material.shader->setName(1, "Stone");
        material.shader->setName(5, "Dissolve \xC3\xA4");
        material.shader->find(1)->place = {-240.0f, 36.0f};
        material.shader->find(ShaderGraph::k_surface)->place = {12.0f, -8.0f};

        ShaderNode mix{.type = ShaderNodeType::Mix};
        mix.setInputNumber(0, -2.5f);
        mix.setInputNumber(2, 0.125f);
        material.shader->add(mix);

        ShaderNode move{.type = ShaderNodeType::MoveTexture};
        move.setInputNumber(static_cast<uint32_t>(MoveTextureInput::Repeat), 4.0f);
        const uint32_t moveId = material.shader->add(move);
        const uint32_t time = material.shader->add({.type = ShaderNodeType::Time});
        material.shader->join({{time, 1}, {moveId, 0}});
        material.shader->join({{moveId}, place(1)});

        ShaderNode noise{.type = ShaderNodeType::Noise};
        noise.setInputNumber(0, 0.5f);
        const uint32_t noiseId = material.shader->add(noise);
        material.shader->join({{moveId}, {noiseId, 1}});

        ShaderNode edge{.type = ShaderNodeType::EdgeGlow};
        edge.setInputNumber(0, 8.0f);
        material.shader->add(edge);
        REQUIRE(saveMaterial(path, material));

        MaterialFile loaded;
        REQUIRE(loadMaterial(path, loaded));
        CHECK(loaded == material);
        CHECK(loaded.shader->find(1)->name == "Stone");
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

        REQUIRE(loadMaterial(folder.write("numbers.vlxmaterial", R"({"formatVersion": 1, "nodes": [{"id": 1, "type": "mix", "inputs": {"a": 5, "amount": 8, "other": 3}}]})"), loaded));
        CHECK(loaded.shader->find(1)->getInputNumber(0) == 5.0f);
        CHECK(loaded.shader->find(1)->getInputNumber(1) == 1.0f);
        CHECK(loaded.shader->find(1)->getInputNumber(2) == 1.0f);

        REQUIRE(loadMaterial(folder.write("place.vlxmaterial", R"({"formatVersion": 1, "nodes": [{"id": 1, "type": "texture", "inputs": {"place": 5}}]})"), loaded));
        CHECK(loaded.shader->find(1)->inputNumbers.empty());

        REQUIRE(loadMaterial(folder.write("small.vlxmaterial", R"({"formatVersion": 1, "nodes": [{"id": 1, "type": "noise", "inputs": {"size": -5}}, {"id": 2, "type": "edgeGlow", "inputs": {"sharpness": 1000}}]})"), loaded));
        CHECK(loaded.shader->find(1)->getInputNumber(0) == 0.01f);
        CHECK(loaded.shader->find(2)->getInputNumber(0) == 100.0f);

        REQUIRE(loadMaterial(folder.write("names.vlxmaterial", R"({"formatVersion": 1, "nodes": [{"id": 1, "type": "color", "name": "Fire"}, {"id": 2, "type": "number", "name": "Fire"}, {"id": 3, "type": "add", "name": "Sum"}]})"), loaded));
        CHECK(loaded.shader->find(1)->name == "Fire");
        CHECK(loaded.shader->find(2)->name == "Fire 2");
        CHECK(loaded.shader->find(3)->name.empty());

        CHECK_FALSE(loadMaterial(folder.write("unknown.vlxmaterial",R"({"formatVersion": 1, "nodes": [{"id": 1, "type": "magic"}]})"), loaded));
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

    TEST_CASE("Shader writer: a texture is read at the place that its line brings")
    {
        ShaderGraph graph = makeMoving(TextureContent::Color);
        const std::string text = ShaderWriter(ShaderPlan(graph)).getText();
        CHECK(text.find("    vec2 box0 = runTime(readNumber(loadBoxValue(material, 0)));\n") != std::string::npos);
        CHECK(text.find("    TexturePlace box1 = moveTexture(uv, box0.x, box0.y, readNumber(loadBoxValue(material, 1)));\n") != std::string::npos);
        CHECK(text.find("    vec4 box2 = readTexture(loadBoxValue(material, 2), box1);\n") != std::string::npos);
        CHECK(text.find("vec3(box0.y);\n") != std::string::npos);

        graph.cut(place(3));
        CHECK(ShaderWriter(ShaderPlan(graph)).getText().find("readTexture(loadBoxValue(material, 0), TexturePlace(uv, 1.0))") != std::string::npos);
    }

    TEST_CASE("Shader writer: noise and edge glow read their numbers and the place")
    {
        ShaderGraph graph = makeHologram();
        const std::string text = ShaderWriter(ShaderPlan(graph)).getText();
        CHECK(text.find("    float box2 = makeNoise(readNumber(loadBoxValue(material, 3)), box1, findUvStep(uv));\n") != std::string::npos);
        CHECK(text.find("    float box3 = makeEdgeGlow(readNumber(loadBoxValue(material, 4)));\n") != std::string::npos);
        CHECK(text.find("    inputs.emissive = material.glowBrightness * vec3(box3);\n") != std::string::npos);

        graph.cut({3, 1});
        CHECK(ShaderWriter(ShaderPlan(graph)).getText().find("makeNoise(readNumber(loadBoxValue(material, 0)), TexturePlace(uv, 1.0), findUvStep(uv))") != std::string::npos);
    }

    TEST_CASE("Shader writer: the holes get a part of their own with only the boxes that lead there")
    {
        ShaderGraph graph = makeDissolve();
        const ShaderPlan plan(graph);
        const ShaderWriter writer(plan);
        const std::string& text = writer.getText();

        const size_t holes = text.find("float findCutOut(MaterialData material, vec2 uv)\n");
        const size_t inputs = text.find("MaterialInputs loadMaterialInputs(MaterialData material, vec2 uv)\n");
        REQUIRE(holes != std::string::npos);
        REQUIRE(inputs != std::string::npos);
        REQUIRE(holes < inputs);

        const std::string holesText = text.substr(holes, inputs - holes);
        CHECK(text.find("#define VLX_BOXES_CUT_OUT\n") < holes);
        CHECK(holesText.find("makeNoise(") != std::string::npos);
        CHECK(holesText.find("readTexture(") == std::string::npos);
        CHECK(holesText.find("#ifndef VLX_ONLY_CUT_OUT\n") != std::string::npos);
        CHECK(text.substr(inputs).find("makeNoise(") != std::string::npos);
        CHECK(text.ends_with("#endif\n"));

        std::istringstream lines(text);
        std::string content;
        bool namesSurface = false;

        for(uint32_t line = 1; std::getline(lines, content); ++line)
        {
            if(content.starts_with("    return box"))
                namesSurface = writer.findStep(line) == static_cast<uint32_t>(plan.getSteps().size() - 1);
        }

        CHECK(namesSurface);

        graph.cut(surface(SurfaceInput::Glow));
        const std::string onlyHoles = ShaderWriter(ShaderPlan(graph)).getText();
        CHECK(onlyHoles.substr(onlyHoles.find("MaterialInputs loadMaterialInputs(")).find("makeNoise(") == std::string::npos);

        graph.cut(surface(SurfaceInput::CutOut));
        const std::string solid = ShaderWriter(ShaderPlan(graph)).getText();
        CHECK(solid.find("CUT_OUT") == std::string::npos);
        CHECK(solid.find("findCutOut") == std::string::npos);
    }

    TEST_CASE("Shader compiler: the ball gets a shader for its holes only when boxes make them")
    {
        const TestFolder folder;
        const ShaderCompiler compiler(VLX_TESTS_SHADER_SOURCES);
        const ShaderCache cache(folder.getPath());

        ShaderGraph graph = makeDissolve();
        const CompiledMaterial holes = MaterialCompiler::compileNow(compiler, cache, ShaderPlan(graph));
        INFO(holes.log);
        REQUIRE(holes.program);
        CHECK_FALSE(holes.cached);
        CHECK_FALSE(holes.program->preview.empty());
        CHECK_FALSE(holes.program->cutOut.empty());

        const CompiledMaterial again = MaterialCompiler::compileNow(compiler, cache, ShaderPlan(graph));
        REQUIRE(again.program);
        CHECK(again.cached);
        CHECK(again.program->cutOut == holes.program->cutOut);

        graph.cut(surface(SurfaceInput::CutOut));
        const CompiledMaterial solid = MaterialCompiler::compileNow(compiler, cache, ShaderPlan(graph));
        REQUIRE(solid.program);
        CHECK(solid.program->cutOut.empty());
    }

    TEST_CASE("Shader compiler: noise and edge glow become a program for the ball")
    {
        const TestFolder folder;
        const ShaderCompiler compiler(VLX_TESTS_SHADER_SOURCES);

        const CompiledMaterial compiled = MaterialCompiler::compileNow(compiler, ShaderCache(folder.getPath()), ShaderPlan(makeHologram()));
        INFO(compiled.log);
        REQUIRE(compiled.program);
        CHECK(compiled.program->moves);
        CHECK(compiled.program->valueCount == 5);
    }

    TEST_CASE("Shader compiler: only a program with time moves")
    {
        const TestFolder folder;
        const ShaderCompiler compiler(VLX_TESTS_SHADER_SOURCES);
        const ShaderCache cache(folder.getPath());

        for(const TextureContent content : {TextureContent::Color, TextureContent::Normal})
        {
            const CompiledMaterial moving = MaterialCompiler::compileNow(compiler, cache, ShaderPlan(makeMoving(content)));
            INFO(moving.log);
            REQUIRE(moving.program);
            CHECK(moving.program->moves);
            CHECK(moving.program->valueCount == 3);
        }

        const CompiledMaterial still = MaterialCompiler::compileNow(compiler, cache, ShaderPlan(makeMixed()));
        REQUIRE(still.program);
        CHECK_FALSE(still.program->moves);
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
        CHECK(compiled.program->valueCount == plan.getValues().size());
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
        REQUIRE(mixed.program);
        CHECK(mixed.program->valueCount == 3);

        ShaderGraph numbers;
        const uint32_t sum = numbers.add({.type = ShaderNodeType::Add});
        numbers.join({{sum}, surface(SurfaceInput::Roughness)});
        const CompiledMaterial added = MaterialCompiler::compileNow(compiler, cache, ShaderPlan(numbers));
        INFO(added.log);
        REQUIRE(added.program);
        CHECK(added.program->valueCount == 2);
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

        const uint32_t product = material.shader->add({.type = ShaderNodeType::Multiply});
        material.shader->join({{number}, {product, 0}});
        material.shader->join({{product}, surface(SurfaceInput::Roughness)});
        shader.compile(*material.shader, folder.getPath());
        REQUIRE(waitFor(finish));

        material.shader->find(product)->setInputNumber(1, 0.25f);
        CHECK(shader.getState(*material.shader) == MaterialShader::State::Compiled);
        CHECK(shader.makeShown(material) == material);

        material.shader->cut(surface(SurfaceInput::BaseColor));
        material.shader->find(product)->setInputNumber(1, 0.75f);
        CHECK(shader.getState(*material.shader) == MaterialShader::State::Changed);
        CHECK(shader.makeShown(material).shader->find(product)->getInputNumber(1) == 0.75f);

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

    TEST_CASE("Material compiler: balls with the same boxes share one shader until the last one is gone")
    {
        const TestFolder folder;
        core::ThreadPool threadPool(2);
        MaterialCompiler compiler(threadPool, VLX_TESTS_SHADER_SOURCES);
        std::vector<gpu::Shader> unused;
        compiler.onUnused = [&unused](const gpu::Shader& shader) { unused.push_back(shader); };

        ShaderGraph graph;
        const uint32_t color = graph.add({.type = ShaderNodeType::Color, .color = {1.0f, 0.0f, 0.0f}});
        graph.join({{color}, surface(SurfaceInput::BaseColor)});

        MaterialShader parent(compiler);
        parent.compile(graph, folder.getPath());
        REQUIRE(waitFor([&]
        {
            compiler.update();
            return parent.update();
        }));

        graph.find(color)->color = {0.0f, 0.0f, 1.0f};
        MaterialShader child(compiler);
        child.compile(graph, folder.getPath());
        REQUIRE(child.update());
        REQUIRE(child.getProgram());
        CHECK(child.getProgram() == parent.getProgram());

        const gpu::Shader shader = child.getProgram()->preview;
        parent.reset();
        compiler.update();
        CHECK(unused.empty());

        child.reset();
        compiler.update();
        CHECK(unused == std::vector{shader});

        child.compile(graph, folder.getPath());
        CHECK_FALSE(child.update());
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

    TEST_CASE("Make shader: a leaf keeps its holes from the alpha of its color texture")
    {
        MaterialFile material;
        material.surface = engine::assets::AlphaMode::Mask;
        CHECK_FALSE(editor::makeShader(material).isJoined(SurfaceInput::CutOut));

        material.baseColorTexture = AssetReference{{}, "leaf.png"};
        const ShaderGraph graph = editor::makeShader(material);
        const std::optional<uint32_t> leaf = graph.findCutOutTexture();
        REQUIRE(leaf);
        CHECK(graph.find(*leaf)->texture == AssetReference{{}, "leaf.png"});
        CHECK(graph.findSource(surface(SurfaceInput::BaseColor))->node == *leaf);

        material.color.a = 0.5f;
        const ShaderGraph weak = editor::makeShader(material);
        CHECK(weak.find(weak.findSource(surface(SurfaceInput::CutOut))->node)->type == ShaderNodeType::Multiply);

        material.surface = engine::assets::AlphaMode::Opaque;
        CHECK_FALSE(editor::makeShader(material).isJoined(SurfaceInput::CutOut));
    }

    TEST_CASE("Make shader: a decal keeps the shape from the alpha of its color texture")
    {
        MaterialFile material;
        material.baseColorTexture = AssetReference{{}, "dirt.png"};
        CHECK_FALSE(editor::makeShader(material).isJoined(SurfaceInput::Opacity));

        material.setSurface(engine::assets::AlphaMode::Decal);
        const ShaderGraph graph = editor::makeShader(material);
        const std::optional<ShaderEnd> source = graph.findSource(surface(SurfaceInput::Opacity));
        REQUIRE(source);
        CHECK(source->pin == 4);
        CHECK(graph.find(source->node)->texture == AssetReference{{}, "dirt.png"});
        CHECK(graph.find(source->node)->content == TextureContent::Color);
        CHECK(graph.findSource(surface(SurfaceInput::BaseColor))->node == source->node);

        material.opacity = 0.5f;
        const ShaderGraph weak = editor::makeShader(material);
        CHECK(weak.find(weak.findSource(surface(SurfaceInput::Opacity))->node)->type == ShaderNodeType::Multiply);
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
