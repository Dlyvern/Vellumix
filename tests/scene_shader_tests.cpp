#include "test_fire.hpp"
#include "test_folder.hpp"
#include "wait_for.hpp"

#include "box_values.hpp"
#include "draw_items.hpp"
#include "program_pipelines.hpp"
#include "shader/scene_shaders.hpp"
#include "translucent_draw.hpp"

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_graph.hpp"
#include "engine/assets/shader_plan.hpp"
#include "engine/scene_programs.hpp"

#include "vellumix/core/thread_pool.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vlx::tests
{
    using editor::SceneShaders;
    using engine::BoxValueGpuData;
    using engine::BoxValues;
    using engine::DrawBatch;
    using engine::MeshPipelines;
    using engine::ProgramId;
    using engine::ProgramPipelines;
    using engine::SceneProgram;
    using engine::ScenePrograms;
    using engine::TranslucentDraw;
    using engine::assets::AlphaMode;
    using engine::assets::AssetId;
    using engine::assets::MaterialFile;
    using engine::assets::ShaderEnd;
    using engine::assets::ShaderGraph;
    using engine::assets::ShaderNodeType;
    using engine::assets::ShaderPlan;
    using engine::assets::SurfaceInput;

    static constexpr const char* k_brokenBoxes = "#error broken\n";

    class PaintedScene
    {
    public:
        explicit PaintedScene(const std::filesystem::path& sources = VLX_TESTS_SHADER_SOURCES)
        {
            std::filesystem::create_directories(folder.getPath() / "assets");
            REQUIRE(database.scan(folder.getPath() / "assets"));
            restart(sources);
        }

        void restart(const std::filesystem::path& sources = VLX_TESTS_SHADER_SOURCES)
        {
            programs = {};
            shaders = std::make_unique<SceneShaders>(threadPool, sources, database, programs);
            shaders->onReady = [this](const std::filesystem::path& material) { ready.push_back(material); };
            shaders->onUnused = [this](const gpu::Shader& shader) { unused.push_back(shader); };
        }

        std::filesystem::path addMaterial(uint64_t id, const std::string& name, const MaterialFile& material)
        {
            const std::filesystem::path path = folder.getPath() / "assets" / (name + ".vlxmaterial");
            REQUIRE(engine::assets::saveMaterial(path, material));
            database.add(AssetId{id}, path);
            return path;
        }

        void finish()
        {
            REQUIRE(waitFor([this]
            {
                shaders->update();
                return !shaders->isCompiling();
            }));
        }

        TestFolder folder;
        engine::assets::AssetDatabase database;
        core::ThreadPool threadPool{2};
        ScenePrograms programs;
        std::unique_ptr<SceneShaders> shaders;
        std::vector<std::filesystem::path> ready;
        std::vector<gpu::Shader> unused;
    };

    static MaterialFile makePaint(SurfaceInput input)
    {
        MaterialFile paint;
        paint.shader.emplace();
        const uint32_t number = paint.shader->add({.type = ShaderNodeType::Number, .number = 0.5f});
        paint.shader->join({{number}, {ShaderGraph::k_surface, static_cast<uint32_t>(input)}});
        return paint;
    }

    static std::string getSetup(const MaterialFile& material)
    {
        return SceneProgram::makeSetup(ShaderPlan(*material.shader), material.surface);
    }

    static MaterialFile makeGlass(SurfaceInput input)
    {
        MaterialFile glass = makePaint(input);
        glass.surface = AlphaMode::Translucent;
        return glass;
    }

    static MaterialFile makeDecal(SurfaceInput input)
    {
        MaterialFile decal = makePaint(input);
        decal.setSurface(AlphaMode::Decal);
        return decal;
    }

    static std::vector<BoxValueGpuData> makeValues(size_t count, float value)
    {
        return std::vector<BoxValueGpuData>(count, {.value = math::Vec3(value)});
    }

    static gpu::Shader makeShader(uint32_t content)
    {
        return gpu::Shader(std::vector<uint32_t>{content});
    }

    TEST_CASE("Scene programs: one program per setup, an old number never means a new program")
    {
        ScenePrograms programs;
        const uint64_t start = programs.getRevision();
        CHECK_FALSE(programs.find("red").valid());
        CHECK_FALSE(programs.get({}));

        const ProgramId red = programs.add({.setup = "red", .valueCount = 1});
        const ProgramId blue = programs.add({.setup = "blue", .valueCount = 2});
        CHECK(programs.getRevision() != start);
        CHECK(programs.find("red") == red);
        CHECK(programs.find("blue") == blue);
        CHECK(programs.get(blue)->valueCount == 2);
        CHECK(programs.getAll().size() == 2);

        const uint64_t before = programs.getRevision();
        programs.remove(red);
        CHECK(programs.getRevision() != before);
        CHECK_FALSE(programs.get(red));
        CHECK_FALSE(programs.find("red").valid());

        const ProgramId green = programs.add({.setup = "green"});
        CHECK(green != red);
        CHECK_FALSE(programs.get(red));

        const ProgramId newBlue = programs.add({.setup = "blue", .valueCount = 3});
        CHECK_FALSE(programs.get(blue));
        CHECK(programs.find("blue") == newBlue);
        CHECK(programs.getAll().size() == 2);
    }

    TEST_CASE("Scene programs: every material with boxes asks for its program")
    {
        for(const AlphaMode surface : {AlphaMode::Opaque, AlphaMode::Mask, AlphaMode::Translucent, AlphaMode::Decal})
        {
            CHECK(engine::Material{.alphaMode = surface, .shader = "boxes"}.usesProgram());
            CHECK_FALSE(engine::Material{.alphaMode = surface}.usesProgram());
        }
    }

    TEST_CASE("Box values: every material keeps its own part of the table")
    {
        BoxValues table;
        const auto red = makeValues(3, 0.1f);
        const auto blue = makeValues(2, 0.2f);
        const auto green = makeValues(3, 0.3f);

        const BoxValues::Range first = table.replace({}, red);
        const BoxValues::Range second = table.replace({}, blue);
        CHECK(first.count == 3);
        CHECK(second.count == 2);
        CHECK(table.contains(first, red));
        CHECK(table.contains(second, blue));
        CHECK_FALSE(table.contains(first, green));
        CHECK_FALSE(table.contains(first, blue));

        CHECK(table.replace(first, green) == first);
        CHECK(table.contains(first, green));
        CHECK(table.contains(second, blue));

        const BoxValues::Range none = table.replace(first, {});
        CHECK(none.count == 0);
        CHECK(table.contains(none, {}));

        const BoxValues::Range again = table.replace({}, red);
        CHECK(again == first);
        CHECK(table.contains(again, red));
        CHECK(table.getAll().size() == 5);

        const BoxValues::Range larger = table.replace(second, green);
        CHECK(table.contains(larger, green));
        CHECK(table.contains(again, red));
        CHECK(table.getAll().size() == 8);
    }

    TEST_CASE("Mesh pipelines: only the ground reads the steep material, and a pass without ground pipelines draws it like always")
    {
        MeshPipelines pipelines;
        pipelines.opaque.vertexShader = makeShader(1);
        pipelines.masked.vertexShader = makeShader(1);
        pipelines.masked.constants = {{engine::k_alphaMaskConstant, 1}};
        pipelines.addSwaying();

        CHECK(&pipelines.get(false, false, false, true) == &pipelines.opaque);
        CHECK(&pipelines.get(true, false, true, true) == &pipelines.swayingMasked);

        pipelines.addGround();

        const auto readsGround = [&pipelines](bool isMasked, bool sways, bool isGround)
        {
            const auto& constants = pipelines.get(isMasked, true, sways, isGround).constants;
            return std::ranges::any_of(constants, [](const auto& constant) { return constant.id == engine::k_groundConstant && constant.value == 1; });
        };

        for(const bool isMasked : {false, true})
        {
            for(const bool sways : {false, true})
            {
                CHECK(readsGround(isMasked, sways, true));
                CHECK_FALSE(readsGround(isMasked, sways, false));
            }
        }

        CHECK(pipelines.get(true, false, false, true).constants.size() == 2);
    }

    TEST_CASE("Program pipelines: a group draws with its own shader, without one like always")
    {
        MeshPipelines normal;

        for(gpu::GraphicsPipelineDesc* pipeline : {&normal.opaque, &normal.masked, &normal.subsurface, &normal.maskedSubsurface})
        {
            pipeline->vertexShader = makeShader(1);
            pipeline->fragmentShader = makeShader(2);
        }

        normal.masked.constants = {{engine::k_alphaMaskConstant, 1}};
        normal.subsurface.constants = {{engine::k_subsurfaceConstant, 1}};
        normal.maskedSubsurface.constants = {{engine::k_alphaMaskConstant, 1}, {engine::k_subsurfaceConstant, 1}};
        normal.addSwaying();
        normal.addGround();

        ScenePrograms programs;
        const ProgramId red =programs.add({.setup = "red", .lit = makeShader(10), .surface = makeShader(11), .surfaceWithSubsurface = makeShader(12)});
        const std::vector<DrawBatch> batches{DrawBatch{}, DrawBatch{.program = red}};

        ProgramPipelines pipelines(normal, &SceneProgram::surface);
        CHECK(&pipelines.get(red) == &pipelines.getNormal());

        pipelines.update(batches, programs);
        CHECK(&pipelines.get({}) == &pipelines.getNormal());

        for(const bool isMasked : {false, true})
        {
            for(const bool hasSubsurface : {false, true})
            {
                for(const bool sways : {false, true})
                {
                    for(const bool isGround : {false, true})
                    {
                        CAPTURE(isMasked);
                        CAPTURE(hasSubsurface);
                        CAPTURE(sways);
                        CAPTURE(isGround);
                        const gpu::GraphicsPipelineDesc& own = pipelines.get(red).get(isMasked, hasSubsurface, sways, isGround);
                        gpu::GraphicsPipelineDesc expected = normal.get(isMasked, hasSubsurface, sways, isGround);
                        CHECK(own.fragmentShader == makeShader(11));
                        expected.fragmentShader = makeShader(11);
                        CHECK(own == expected);
                    }
                }
            }
        }

        programs.remove(red);
        pipelines.update(batches, programs);
        CHECK(&pipelines.get(red) == &pipelines.getNormal());

        const ProgramId blue = programs.add({.setup = "blue", .surface = makeShader(21)});
        REQUIRE(blue.index == red.index);
        CHECK(&pipelines.get(blue) == &pipelines.getNormal());

        pipelines.update(std::vector<DrawBatch>{DrawBatch{.program = blue}}, programs);
        CHECK(&pipelines.get(red) == &pipelines.getNormal());
        CHECK(pipelines.get(blue).opaque.fragmentShader == makeShader(21));
    }

    TEST_CASE("Program pipelines: a pipeline without a pixel shader never gets one")
    {
        MeshPipelines normal;
        normal.opaque.vertexShader = makeShader(1);
        normal.masked.vertexShader = makeShader(1);
        normal.masked.fragmentShader = makeShader(2);

        ScenePrograms programs;
        const ProgramId holes = programs.add({.setup = "holes", .cutOut = makeShader(50)});

        ProgramPipelines pipelines(normal, &SceneProgram::cutOut);
        pipelines.update(std::vector<DrawBatch>{DrawBatch{.program = holes}}, programs);
        CHECK(pipelines.get(holes).opaque.fragmentShader.empty());
        CHECK(pipelines.get(holes).masked.fragmentShader == makeShader(50));
    }

    TEST_CASE("Program pipelines: glass draws with its own shader, a program without one draws like always")
    {
        MeshPipelines normal;
        normal.opaque.vertexShader = makeShader(1);
        normal.opaque.fragmentShader = makeShader(2);

        ScenePrograms programs;
        const ProgramId glass = programs.add({.setup = "glass", .translucent = makeShader(30)});
        const ProgramId wall = programs.add({.setup = "wall", .lit = makeShader(40)});
        const std::vector<TranslucentDraw> draws{TranslucentDraw{}, TranslucentDraw{.program = wall}, TranslucentDraw{.program = glass}};

        ProgramPipelines pipelines(normal, &SceneProgram::translucent);
        pipelines.update(draws, programs);
        CHECK(pipelines.get(glass).opaque.fragmentShader == makeShader(30));
        CHECK(&pipelines.get(wall) == &pipelines.getNormal());
        CHECK(&pipelines.get({}) == &pipelines.getNormal());
    }

    TEST_CASE("Scene shaders: a used setup is made once and read from disk the next time")
    {
        PaintedScene scene;
        const MaterialFile paint = makePaint(SurfaceInput::Subsurface);
        const std::string setup = getSetup(paint);
        const std::filesystem::path path = scene.addMaterial(1, "paint", paint);

        scene.shaders->setUsed({{setup, AssetId{1}}});
        CHECK(scene.shaders->isCompiling());
        CHECK_FALSE(scene.programs.find(setup).valid());
        scene.finish();

        const SceneProgram* program = scene.programs.get(scene.programs.find(setup));
        REQUIRE(program);
        CHECK(program->valueCount == 1);
        CHECK(program->hasSubsurface);
        CHECK_FALSE(program->lit.empty());
        CHECK_FALSE(program->surface.empty());
        CHECK_FALSE(program->surfaceWithSubsurface.empty());
        CHECK_FALSE(program->probeLook.empty());
        CHECK_FALSE(program->lit == program->surface);
        CHECK(program->translucent.empty());
        CHECK(program->translucentAsSolid.empty());
        CHECK(program->translucentMotion.empty());
        CHECK(program->backgroundScatter.empty());
        CHECK(scene.ready.empty());

        scene.shaders->setUsed({{setup, AssetId{1}}});
        CHECK_FALSE(scene.shaders->isCompiling());
        CHECK(scene.unused.empty());

        const editor::ShaderCompiler compiler(VLX_TESTS_SHADER_SOURCES);
        const engine::assets::ShaderCache cache(scene.database.getCacheDirectory());
        const SceneShaders::Result again = SceneShaders::compile(compiler, cache, path, setup);
        REQUIRE(again.program);
        CHECK(again.cached);
        CHECK(again.program->surface == program->surface);

        const SceneShaders::Result other = SceneShaders::compile(compiler, cache, path, "other");
        CHECK_FALSE(other.program);
        CHECK(other.error.empty());
    }

    TEST_CASE("Scene shaders: the same boxes on a wall and on glass are two programs")
    {
        PaintedScene scene;
        const MaterialFile wall = makePaint(SurfaceInput::Roughness);
        const MaterialFile glass = makeGlass(SurfaceInput::Roughness);
        const MaterialFile dirty = makeGlass(SurfaceInput::Opacity);
        scene.addMaterial(1, "wall", wall);
        scene.addMaterial(2, "glass", glass);
        scene.addMaterial(3, "dirty", dirty);

        scene.shaders->setUsed({{getSetup(wall), AssetId{1}}, {getSetup(glass), AssetId{2}}, {getSetup(dirty), AssetId{3}}});
        scene.finish();
        REQUIRE(scene.programs.getAll().size() == 3);

        const SceneProgram* rough = scene.programs.get(scene.programs.find(getSetup(glass)));
        REQUIRE(rough);
        CHECK(rough->hasRoughness);
        CHECK_FALSE(rough->translucent.empty());
        CHECK_FALSE(rough->translucentAsSolid.empty());
        CHECK_FALSE(rough->translucentMotion.empty());
        CHECK_FALSE(rough->backgroundScatter.empty());
        CHECK(rough->lit.empty());
        CHECK(rough->surface.empty());
        CHECK(rough->surfaceWithSubsurface.empty());
        CHECK(rough->probeLook.empty());

        const SceneProgram* seeThrough = scene.programs.get(scene.programs.find(getSetup(dirty)));
        REQUIRE(seeThrough);
        CHECK_FALSE(seeThrough->hasRoughness);
        CHECK_FALSE(seeThrough->translucent == rough->translucent);

        const gpu::Shader shared = scene.programs.get(scene.programs.find(getSetup(wall)))->lit;
        CHECK(rough->translucentAsSolid == shared);

        scene.shaders->setUsed({{getSetup(wall), AssetId{1}}, {getSetup(dirty), AssetId{3}}});
        CHECK(scene.programs.getAll().size() == 2);
        CHECK(scene.unused.size() == 3);
        CHECK(std::ranges::none_of(scene.unused, &gpu::Shader::empty));
        CHECK(std::ranges::count(scene.unused, shared) == 0);
    }

    TEST_CASE("Scene shaders: holes from boxes get shaders for depth, movement and clicking")
    {
        PaintedScene scene;
        const MaterialFile wall = makePaint(SurfaceInput::Roughness);
        MaterialFile still = makePaint(SurfaceInput::CutOut);
        still.surface = AlphaMode::Mask;

        MaterialFile moving = still;
        const uint32_t time = moving.shader->add({.type = ShaderNodeType::Time});
        moving.shader->join({{time}, {ShaderGraph::k_surface, static_cast<uint32_t>(SurfaceInput::CutOut)}});

        const MaterialFile glass = makeGlass(SurfaceInput::CutOut);
        scene.addMaterial(1, "wall", wall);
        scene.addMaterial(2, "still", still);
        scene.addMaterial(3, "moving", moving);
        scene.addMaterial(4, "glass", glass);
        scene.shaders->setUsed({{getSetup(wall), AssetId{1}}, {getSetup(still), AssetId{2}}, {getSetup(moving), AssetId{3}}, {getSetup(glass), AssetId{4}}});
        scene.finish();

        const auto get = [&scene](const MaterialFile& material) { return scene.programs.get(scene.programs.find(getSetup(material))); };
        REQUIRE(get(wall));
        REQUIRE(get(still));
        REQUIRE(get(moving));
        REQUIRE(get(glass));

        for(const SceneProgram* holes : {get(still), get(moving)})
        {
            CHECK_FALSE(holes->lit.empty());
            CHECK_FALSE(holes->probeLook.empty());
            CHECK_FALSE(holes->cutOut.empty());
            CHECK_FALSE(holes->cutOutMotion.empty());
            CHECK_FALSE(holes->cutOutMask.empty());
        }

        CHECK_FALSE(get(still)->movesHoles);
        CHECK(get(moving)->movesHoles);

        for(const SceneProgram* solid : {get(wall), get(glass)})
        {
            CHECK(solid->cutOut.empty());
            CHECK(solid->cutOutMotion.empty());
            CHECK(solid->cutOutMask.empty());
            CHECK_FALSE(solid->movesHoles);
        }
    }

    TEST_CASE("Scene shaders: a shader that another material still uses stays")
    {
        PaintedScene scene;
        MaterialFile plain = makePaint(SurfaceInput::CutOut);
        plain.surface = AlphaMode::Mask;

        MaterialFile rough = plain;
        const ShaderEnd number = *rough.shader->findSource({ShaderGraph::k_surface, static_cast<uint32_t>(SurfaceInput::CutOut)});
        rough.shader->join({number, {ShaderGraph::k_surface, static_cast<uint32_t>(SurfaceInput::Roughness)}});

        scene.addMaterial(1, "plain", plain);
        scene.addMaterial(2, "rough", rough);
        scene.shaders->setUsed({{getSetup(plain), AssetId{1}}, {getSetup(rough), AssetId{2}}});
        scene.finish();

        const SceneProgram* stays = scene.programs.get(scene.programs.find(getSetup(plain)));
        REQUIRE(stays);
        const SceneProgram kept = *stays;
        const SceneProgram gone = *scene.programs.get(scene.programs.find(getSetup(rough)));
        REQUIRE(gone.cutOut == kept.cutOut);

        scene.shaders->setUsed({{getSetup(plain), AssetId{1}}});
        CHECK(std::ranges::count(scene.unused, gone.lit) == 1);
        CHECK(std::ranges::count(scene.unused, kept.cutOut) == 0);

        scene.shaders->setUsed({});
        CHECK(std::ranges::count(scene.unused, kept.cutOut) == 1);
    }

    TEST_CASE("Scene shaders: the boxes of a decal become one shader of their own")
    {
        PaintedScene scene;
        const MaterialFile wall = makePaint(SurfaceInput::Roughness);
        const MaterialFile dirt = makeDecal(SurfaceInput::Roughness);
        scene.addMaterial(1, "wall", wall);
        scene.addMaterial(2, "dirt", dirt);

        scene.shaders->setUsed({{getSetup(wall), AssetId{1}}, {getSetup(dirt), AssetId{2}}});
        scene.finish();
        REQUIRE(scene.programs.getAll().size() == 2);

        const SceneProgram* program = scene.programs.get(scene.programs.find(getSetup(dirt)));
        REQUIRE(program);
        CHECK_FALSE(program->decal.empty());
        CHECK(program->lit.empty());
        CHECK(program->surface.empty());
        CHECK(program->probeLook.empty());
        CHECK(program->translucent.empty());
        CHECK(program->backgroundScatter.empty());
        CHECK(scene.programs.get(scene.programs.find(getSetup(wall)))->decal.empty());
    }

    TEST_CASE("Scene shaders: a moving texture works on walls, glass and decals")
    {
        PaintedScene scene;
        uint64_t id = 0;

        for(const AlphaMode surface : {AlphaMode::Opaque, AlphaMode::Translucent, AlphaMode::Decal})
        {
            MaterialFile water;
            water.setSurface(surface);
            ShaderGraph& graph = water.shader.emplace();
            const uint32_t time = graph.add({.type = ShaderNodeType::Time});
            const uint32_t move = graph.add({.type = ShaderNodeType::MoveTexture});
            const uint32_t texture = graph.add({.type = ShaderNodeType::Texture});
            graph.join({{time}, {move, 0}});
            graph.join({{move}, {texture, 0}});
            graph.join({{texture}, {ShaderGraph::k_surface, static_cast<uint32_t>(SurfaceInput::BaseColor)}});
            graph.join({{texture}, {ShaderGraph::k_surface, static_cast<uint32_t>(SurfaceInput::Normal)}});

            const std::string setup = getSetup(water);
            const std::filesystem::path path = scene.addMaterial(++id, "water" + std::to_string(id), water);
            const editor::ShaderCompiler compiler(VLX_TESTS_SHADER_SOURCES);
            const SceneShaders::Result result = SceneShaders::compile(compiler, engine::assets::ShaderCache(scene.database.getCacheDirectory()), path, setup);

            CAPTURE(setup);
            CHECK(result.error == "");
            CHECK(result.program);
        }
    }

    TEST_CASE("Scene shaders: noise and edge glow work on walls, glass and decals")
    {
        PaintedScene scene;
        uint64_t id = 0;

        for(const AlphaMode surface : {AlphaMode::Opaque, AlphaMode::Translucent, AlphaMode::Decal})
        {
            MaterialFile hologram;
            hologram.setSurface(surface);
            ShaderGraph& graph = hologram.shader.emplace();
            const uint32_t noise = graph.add({.type = ShaderNodeType::Noise});
            const uint32_t edge = graph.add({.type = ShaderNodeType::EdgeGlow});
            graph.join({{noise}, {ShaderGraph::k_surface, static_cast<uint32_t>(SurfaceInput::BaseColor)}});
            graph.join({{edge}, {ShaderGraph::k_surface, static_cast<uint32_t>(SurfaceInput::Roughness)}});

            const std::string setup = getSetup(hologram);
            const std::filesystem::path path = scene.addMaterial(++id, "hologram" + std::to_string(id), hologram);
            const editor::ShaderCompiler compiler(VLX_TESTS_SHADER_SOURCES);
            const SceneShaders::Result result = SceneShaders::compile(compiler, engine::assets::ShaderCache(scene.database.getCacheDirectory()), path, setup);

            CAPTURE(setup);
            CHECK(result.error == "");
            CHECK(result.program);
        }
    }

    TEST_CASE("Scene shaders: a finished game gets the same shaders as the scene, with an error none")
    {
        PaintedScene scene;

        for(const MaterialFile& paint : {makePaint(SurfaceInput::Roughness), makePaint(SurfaceInput::CutOut), makeGlass(SurfaceInput::Opacity), makeDecal(SurfaceInput::Opacity)})
        {
            const std::string setup = getSetup(paint);
            const std::filesystem::path path = scene.addMaterial(1, "paint", paint);
            scene.shaders->setUsed({{setup, AssetId{1}}});
            scene.finish();

            const SceneProgram* program = scene.programs.get(scene.programs.find(setup));
            REQUIRE(program);

            const std::optional<SceneProgram> made = scene.shaders->getProgramMaker()(path, setup);
            REQUIRE(made);
            CHECK(made->setup == setup);
            CHECK(made->valueCount == program->valueCount);
            CHECK(made->hasRoughness == program->hasRoughness);
            CHECK(made->lit == program->lit);
            CHECK(made->probeLook == program->probeLook);
            CHECK(made->cutOut == program->cutOut);
            CHECK(made->cutOutMotion == program->cutOutMotion);
            CHECK(made->translucent == program->translucent);
            CHECK(made->backgroundScatter == program->backgroundScatter);
            CHECK(made->decal == program->decal);
        }

        const std::filesystem::path sources = scene.folder.getPath() / "sources";
        std::filesystem::copy(VLX_TESTS_SHADER_SOURCES, sources);
        scene.folder.write("sources/material_boxes.glsl", k_brokenBoxes);
        scene.restart(sources);

        const MaterialFile paint = makePaint(SurfaceInput::Roughness);
        const std::filesystem::path path = scene.addMaterial(1, "paint", paint);
        CHECK_FALSE(scene.shaders->getProgramMaker()(path, getSetup(paint)));
    }

    TEST_CASE("Scene shaders: a program that no material uses any more goes away with its pipelines")
    {
        PaintedScene scene;
        const MaterialFile rough = makePaint(SurfaceInput::Roughness);
        const MaterialFile metal = makePaint(SurfaceInput::Metallic);
        scene.addMaterial(1, "rough", rough);
        scene.addMaterial(2, "metal", metal);

        scene.shaders->setUsed({{getSetup(rough), AssetId{1}}, {getSetup(metal), AssetId{2}}});
        scene.finish();
        REQUIRE(scene.programs.getAll().size() == 2);
        const SceneProgram gone = *scene.programs.get(scene.programs.find(getSetup(rough)));
        CHECK_FALSE(gone.hasSubsurface);

        scene.shaders->setUsed({{getSetup(metal), AssetId{2}}});
        CHECK(scene.programs.getAll().size() == 1);
        CHECK(scene.programs.find(getSetup(metal)).valid());
        CHECK(scene.unused.size() == 4);

        for(const gpu::Shader& shader : {gone.lit, gone.surface, gone.surfaceWithSubsurface, gone.probeLook})
            CHECK(std::ranges::count(scene.unused, shader) == 1);
    }

    TEST_CASE("Scene shaders: a saved material is shown as soon as its shader is ready")
    {
        PaintedScene scene;
        const MaterialFile rough = makePaint(SurfaceInput::Roughness);
        const std::filesystem::path path = scene.addMaterial(1, "paint", rough);

        SUBCASE("not before")
        {
            scene.shaders->showSaved(path);
            scene.shaders->setUsed({});
            CHECK(scene.ready.empty());
            scene.finish();
            CHECK(scene.ready == std::vector<std::filesystem::path>{path});
            CHECK(scene.programs.find(getSetup(rough)).valid());

            scene.shaders->showSaved(path);
            CHECK(scene.ready.size() == 2);
        }

        SUBCASE("only the last one of two quick saves")
        {
            const MaterialFile metal = makePaint(SurfaceInput::Metallic);
            scene.shaders->showSaved(path);
            scene.shaders->update();
            scene.addMaterial(1, "paint", metal);
            scene.shaders->showSaved(path);
            scene.finish();
            CHECK(scene.ready.size() == 1);
            CHECK(scene.programs.find(getSetup(metal)).valid());
        }

        SUBCASE("at once without boxes")
        {
            scene.addMaterial(1, "paint", MaterialFile());
            scene.shaders->showSaved(path);
            CHECK(scene.ready.size() == 1);
            CHECK_FALSE(scene.shaders->isCompiling());
        }

        SUBCASE("not when its file is gone, but when it is saved again")
        {
            bool hasPipelines = false;
            scene.shaders->canShow = [&hasPipelines](const MaterialFile&, ProgramId) { return hasPipelines; };
            scene.shaders->showSaved(path);
            scene.finish();
            CHECK(scene.programs.find(getSetup(rough)).valid());

            std::filesystem::remove(path);
            hasPipelines = true;
            scene.finish();
            CHECK(scene.ready.empty());

            scene.addMaterial(1, "paint", rough);
            scene.shaders->showSaved(path);
            CHECK(scene.ready.size() == 1);
        }

        SUBCASE("a wall that becomes glass gets another program")
        {
            scene.shaders->showSaved(path);
            scene.finish();

            const MaterialFile glass = makeGlass(SurfaceInput::Roughness);
            scene.addMaterial(1, "paint", glass);
            scene.shaders->showSaved(path);
            CHECK(scene.ready.size() == 1);
            scene.finish();
            CHECK(scene.ready.size() == 2);
            CHECK(scene.programs.find(getSetup(glass)).valid());
        }
    }

    TEST_CASE("Scene shaders: a saved parent shows its children too, all of them with one shader")
    {
        PaintedScene scene;
        const MaterialFile fire = makeFire();
        const engine::assets::AssetReference link{{}, "Fire.vlxmaterial"};
        const std::filesystem::path parent = scene.addMaterial(1, "Fire", fire);
        const std::filesystem::path blue = scene.addMaterial(2, "Blue", makeChild(fire, link, {0.0f, 0.0f, 1.0f}));
        const std::filesystem::path green = scene.addMaterial(3, "Green", makeChild(fire, link, {0.0f, 1.0f, 0.0f}));
        scene.addMaterial(4, "Other", makePaint(SurfaceInput::Metallic));
        REQUIRE(scene.database.scan(parent.parent_path()));

        SUBCASE("the parent")
        {
            scene.shaders->showSaved(parent);
            scene.finish();
            std::ranges::sort(scene.ready);
            CHECK(scene.ready == std::vector{blue, parent, green});
        }

        SUBCASE("one child")
        {
            scene.shaders->showSaved(blue);
            scene.finish();
            CHECK(scene.ready == std::vector{blue});
        }

        CHECK(scene.programs.getAll().size() == 1);
        CHECK(scene.programs.find(getSetup(fire)).valid());
    }

    TEST_CASE("Scene shaders: with an error the scene keeps its look, the next save tries again")
    {
        PaintedScene scene;
        const std::filesystem::path sources = scene.folder.getPath() / "sources";
        std::filesystem::copy(VLX_TESTS_SHADER_SOURCES, sources);
        const std::filesystem::path boxes = sources / "material_boxes.glsl";
        std::filesystem::copy_file(boxes, sources / "good.glsl");
        scene.folder.write("sources/material_boxes.glsl", k_brokenBoxes);
        scene.restart(sources);

        const MaterialFile paint = makePaint(SurfaceInput::Roughness);
        const std::string setup = getSetup(paint);
        const std::filesystem::path path = scene.addMaterial(1, "paint", paint);

        scene.shaders->showSaved(path);
        scene.finish();
        CHECK(scene.ready.empty());
        CHECK_FALSE(scene.programs.find(setup).valid());

        scene.shaders->setUsed({{setup, AssetId{1}}});
        CHECK_FALSE(scene.shaders->isCompiling());

        std::filesystem::copy_file(sources / "good.glsl", boxes, std::filesystem::copy_options::overwrite_existing);
        scene.shaders->showSaved(path);
        scene.finish();
        CHECK(scene.ready.size() == 1);
        CHECK(scene.programs.find(setup).valid());

        scene.shaders->setUsed({});
        CHECK_FALSE(scene.programs.find(setup).valid());
        scene.shaders->setUsed({{setup, AssetId{1}}});
        scene.finish();
        CHECK(scene.programs.find(setup).valid());
    }
} //namespace vlx::tests
