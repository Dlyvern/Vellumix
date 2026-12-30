#include "test_folder.hpp"
#include "test_textures.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/assets/shader_graph.hpp"
#include "engine/assets/shader_plan.hpp"
#include "engine/assets/texture_import.hpp"
#include "engine/scene_programs.hpp"

#include "material_textures.hpp"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace vlx::tests
{
    using engine::MaterialTextures;
    using engine::assets::MaterialData;
    using engine::assets::ShaderGraph;
    using engine::assets::ShaderNode;
    using engine::assets::ShaderNodeType;
    using engine::assets::SurfaceInput;
    using engine::assets::TextureContent;
    using engine::assets::TextureKind;

    static const std::string k_paintName = "Paint";

    class PaintedProject
    {
    public:
        PaintedProject()
        {
            for(const char* texture : {"stone.tga", "mask.tga", "bumps.tga"})
                writeTga(folder.getPath() / texture, 1, {{255, 128, 0, 255}});

            REQUIRE(database.scan(folder.getPath()));
            model.materialsData.push_back({.name = k_paintName});
        }

        MaterialTextures make(const engine::assets::MaterialFile& paint, MaterialTextures::Purpose purpose) const
        {
            return MaterialTextures(database, model, {}, {{k_paintName, paint}}, purpose);
        }

        TestFolder folder;
        engine::assets::AssetDatabase database;
        engine::assets::ModelData model;
    };

    static ShaderNode makeTexture(const std::string& path, TextureContent content)
    {
        return {.type = ShaderNodeType::Texture, .texture = engine::assets::AssetReference{{}, path}, .content = content};
    }

    static engine::assets::MaterialFile makePaintWithBoxes()
    {
        const auto surface = [](SurfaceInput input) { return engine::assets::ShaderEnd{ShaderGraph::k_surface, static_cast<uint32_t>(input)}; };

        ShaderGraph graph;
        const uint32_t stone = graph.add(makeTexture("stone.tga", TextureContent::Color));
        const uint32_t color = graph.add({.type = ShaderNodeType::Color, .color = {0.1f, 0.5f, 0.2f}});
        const uint32_t number = graph.add({.type = ShaderNodeType::Number, .number = 0.25f});
        const uint32_t bumps = graph.add(makeTexture("bumps.tga", TextureContent::Normal));
        const uint32_t mask = graph.add(makeTexture("mask.tga", TextureContent::Numbers));
        const uint32_t lost = graph.add(makeTexture("lost.tga", TextureContent::Color));
        const uint32_t product = graph.add({.type = ShaderNodeType::Multiply});

        graph.join({{stone}, {product, 0}});
        graph.join({{color}, {product, 1}});
        graph.join({{product}, surface(SurfaceInput::BaseColor)});
        graph.join({{bumps}, surface(SurfaceInput::Normal)});
        graph.join({{number}, surface(SurfaceInput::Roughness)});
        graph.join({{mask, 1}, surface(SurfaceInput::Metallic)});
        graph.join({{lost}, surface(SurfaceInput::Glow)});

        engine::assets::MaterialFile paint;
        paint.shader = graph;
        return paint;
    }

    TEST_CASE("Material textures: a material with boxes gets one value per box, in the order of the plan")
    {
        const PaintedProject project;
        const engine::assets::MaterialFile paint = makePaintWithBoxes();
        const MaterialTextures textures = project.make(paint, MaterialTextures::Purpose::Preview);

        const engine::assets::ShaderPlan plan(*paint.shader);
        const std::vector<uint32_t>& nodes = plan.getValueNodes();
        const std::vector<MaterialTextures::BoxValue>& values = textures.getMaterials().at(0).boxValues;
        REQUIRE(nodes.size() == 6);
        REQUIRE(values.size() == nodes.size());

        const std::vector<std::optional<engine::assets::TextureImport>> imports = textures.findImports();

        for(size_t i = 0; i < nodes.size(); ++i)
        {
            CAPTURE(i);
            const ShaderNode& node = *paint.shader->find(nodes[i]);
            const MaterialTextures::BoxValue& value = values[i];
            CHECK(value.content == node.content);
            CHECK(value.texture.has_value() == (node.type == ShaderNodeType::Texture));

            if(node.type == ShaderNodeType::Color)
                CHECK(value.value == node.color);
            else if(node.type == ShaderNodeType::Number)
                CHECK(value.value == math::Vec3(node.number));
            else if(node.texture->lastPath == "lost.tga")
                CHECK(value.texture == MaterialData::k_noTexture);
            else
            {
                REQUIRE(*value.texture < textures.getTextureCount());
                CHECK(textures.getTextures()[*value.texture].path.filename() == node.texture->lastPath);
                CHECK(textures.getTextures()[*value.texture].srgb == (node.content == TextureContent::Color));
                REQUIRE(imports[*value.texture].has_value());

                const TextureKind kind = node.content == TextureContent::Color ? TextureKind::Color : node.content == TextureContent::Normal ? TextureKind::Normal : TextureKind::Data;
                CHECK(imports[*value.texture]->kind == kind);
            }
        }
    }

    TEST_CASE("Material textures: in the scene a material keeps its normal look beside its boxes")
    {
        const PaintedProject project;
        engine::assets::MaterialFile paint = makePaintWithBoxes();
        paint.baseColorTexture = {{}, "bumps.tga"};
        paint.normalTexture = {{}, "bumps.tga"};
        paint.glow = {0.5f, 0.0f, 0.0f};
        const std::string setup = engine::assets::ShaderPlan(*paint.shader).getSetup();

        SUBCASE("solid")
        {
            const MaterialTextures textures = project.make(paint, MaterialTextures::Purpose::Scene);
            const MaterialTextures::UsedMaterial& used = textures.getMaterials().at(0);
            CHECK(used.data.baseColorTexture < textures.getTextureCount());
            CHECK(used.data.normalTexture < textures.getTextureCount());
            CHECK(used.data.emissive == paint.glow);
            CHECK(used.settings.subsurface == 0.0f);
            CHECK(used.shader == setup);
            CHECK(used.boxValues.size() == 6);
        }

        SUBCASE("glass")
        {
            paint.surface = engine::assets::AlphaMode::Translucent;
            const MaterialTextures textures = project.make(paint, MaterialTextures::Purpose::Scene);
            const MaterialTextures::UsedMaterial& used = textures.getMaterials().at(0);
            CHECK(used.data.baseColorTexture < textures.getTextureCount());
            CHECK(used.shader == engine::SceneProgram::makeSetup(engine::assets::ShaderPlan(*paint.shader), paint.surface));
            CHECK(used.shader != setup);
            CHECK(used.boxValues.size() == 6);
        }

        SUBCASE("glass on the preview ball")
        {
            paint.surface = engine::assets::AlphaMode::Translucent;
            const MaterialTextures textures = project.make(paint, MaterialTextures::Purpose::Preview);
            CHECK(textures.getMaterials().at(0).shader == setup);
            CHECK(textures.getMaterials().at(0).boxValues.size() == 6);
        }

        SUBCASE("the preview ball only has the boxes")
        {
            const MaterialTextures textures = project.make(paint, MaterialTextures::Purpose::Preview);
            const MaterialTextures::UsedMaterial& used = textures.getMaterials().at(0);
            CHECK(used.data.baseColorTexture == MaterialData::k_noTexture);
            CHECK(used.data.normalTexture == MaterialData::k_noTexture);
            CHECK(used.data.emissive == paint.glow);
            CHECK(used.shader == setup);
            CHECK(used.boxValues.size() == 6);
        }
    }

    TEST_CASE("Material textures: occlusion, roughness and metal of different files become one texture")
    {
        const PaintedProject project;

        engine::assets::MaterialFile paint;
        paint.occlusionTexture = {{}, "stone.tga"};
        paint.roughnessTexture = {{}, "mask.tga"};
        paint.metallicTexture = {{}, "bumps.tga"};

        const MaterialTextures textures = project.make(paint, MaterialTextures::Purpose::Scene);
        const uint32_t orm = textures.getMaterials().at(0).orm;
        REQUIRE(orm < textures.getTextureCount());
        CHECK(textures.isCombined(orm));
        CHECK(textures.getSource(orm).getFiles().size() == 3);

        paint.occlusionTexture.reset();
        paint.roughnessTexture.reset();
        paint.metallicTexture.reset();
        paint.occlusionRoughnessMetalTexture = {{}, "mask.tga"};

        const MaterialTextures packed = project.make(paint, MaterialTextures::Purpose::Scene);
        CHECK_FALSE(packed.isCombined(packed.getMaterials().at(0).orm));
        CHECK(packed.getTextureCount() == 1);
    }
} //namespace vlx::tests
