#include "test_folder.hpp"

#include "linear_color.hpp"
#include "material_document.hpp"
#include "material_graph.hpp"
#include "surface_numbers.hpp"

#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_graph.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <optional>
#include <string>

namespace vlx::tests
{
    using editor::MaterialDocument;
    using editor::MaterialGraph;
    using editor::MaterialNode;
    using engine::assets::AlphaMode;
    using engine::assets::AssetReference;
    using engine::assets::MaterialFile;
    using engine::assets::SurfaceInput;

    static MaterialFile makeTextured()
    {
        MaterialFile material;
        material.roughness = 1.0f;
        material.metallic = 1.0f;
        material.baseColorTexture = AssetReference{{}, "wood/color.png"};
        material.normalTexture = AssetReference{{}, "wood/normal.png"};
        material.occlusionRoughnessMetalTexture = AssetReference{{}, "wood/orm.png"};
        return material;
    }

    static const MaterialGraph::Pin& findInput(const MaterialGraph& graph, const std::string& name)
    {
        const MaterialGraph::Node* surface = graph.find(MaterialNode::Surface);
        REQUIRE(surface);

        const auto pin = std::ranges::find(surface->inputs, name, &MaterialGraph::Pin::name);
        REQUIRE(pin != surface->inputs.end());
        return *pin;
    }

    static bool hasWire(const MaterialGraph& graph, const MaterialGraph::Wire& wire)
    {
        return std::ranges::find(graph.wires, wire) != graph.wires.end();
    }

    static void openMaterial(MaterialDocument& document, const TestFolder& folder, const MaterialFile& material)
    {
        const std::filesystem::path path = folder.getPath() / "Wood.vlxmaterial";
        REQUIRE(saveMaterial(path, material));
        REQUIRE(document.open(path));
    }

    static void setRoughness(MaterialDocument& document, float roughness)
    {
        MaterialFile material = document.getMaterial();
        material.roughness = roughness;
        document.change("Change Roughness", material);
    }

    TEST_CASE("Material graph: a texture alone goes straight into the surface")
    {
        const MaterialGraph graph = MaterialGraph::make(makeTextured(), false);

        CHECK_FALSE(graph.find(MaterialNode::Color));
        CHECK_FALSE(graph.find(MaterialNode::Multiply));
        CHECK(hasWire(graph, {MaterialNode::BaseColorTexture, "Color", MaterialNode::Surface, "Base color"}));
        CHECK(hasWire(graph, {MaterialNode::NormalTexture, "Normal", MaterialNode::Surface, "Normal"}));
        CHECK(hasWire(graph, {MaterialNode::PackedTexture, "Roughness", MaterialNode::Surface, "Roughness"}));
        CHECK(hasWire(graph, {MaterialNode::PackedTexture, "Metallic", MaterialNode::Surface, "Metallic"}));
        CHECK(hasWire(graph, {MaterialNode::PackedTexture, "Occlusion", MaterialNode::Surface, "Occlusion"}));
        CHECK(graph.wires.size() == 5);
    }

    TEST_CASE("Material graph: a color is multiplied with the texture")
    {
        MaterialFile material = makeTextured();
        const MaterialGraph white = MaterialGraph::make(material, true);
        material.color = {0.5f, 1.0f, 1.0f, 1.0f};
        const MaterialGraph tinted = MaterialGraph::make(material, false);

        for(const MaterialGraph& graph : {white, tinted})
        {
            CHECK(hasWire(graph, {MaterialNode::Color, "Color", MaterialNode::Multiply, "A"}));
            CHECK(hasWire(graph, {MaterialNode::BaseColorTexture, "Color", MaterialNode::Multiply, "B"}));
            CHECK(hasWire(graph, {MaterialNode::Multiply, "Result", MaterialNode::Surface, "Base color"}));
            CHECK_FALSE(hasWire(graph, {MaterialNode::BaseColorTexture, "Color", MaterialNode::Surface, "Base color"}));
        }

        const MaterialGraph plain = MaterialGraph::make(MaterialFile{}, false);
        CHECK(plain.nodes.size() == 2);
        CHECK(plain.wires == std::vector<MaterialGraph::Wire>{{MaterialNode::Color, "Color", MaterialNode::Surface, "Base color"}});
    }

    TEST_CASE("Material graph: the surface shows a number where no texture is joined")
    {
        MaterialFile material;
        material.roughness = 0.25f;
        material.glow = {0.0f, 3.0f, 1.0f};

        const MaterialGraph plain = MaterialGraph::make(material, false);
        CHECK(findInput(plain, "Roughness").value == "0.25");
        CHECK(findInput(plain, "Metallic").value == "0.00");
        CHECK(findInput(plain, "Glow").value == "3.00");
        CHECK_FALSE(findInput(plain, "Occlusion").enabled);
        CHECK_FALSE(findInput(plain, "Cut-out").enabled);
        CHECK_FALSE(findInput(plain, "Subsurface").enabled);
        CHECK_FALSE(findInput(plain, "Opacity").enabled);

        material.surface = AlphaMode::Translucent;
        material.opacity = 0.4f;
        CHECK(findInput(MaterialGraph::make(material, false), "Opacity").value == "0.40");

        material = makeTextured();
        material.metallic = 0.5f;
        material.occlusion = 0.0f;
        material.surface = AlphaMode::Mask;
        material.subsurface = 0.8f;

        const MaterialGraph textured = MaterialGraph::make(material, false);
        CHECK(findInput(textured, "Roughness").value.empty());
        CHECK(findInput(textured, "Metallic").value == "\xC3\x97 0.50");
        CHECK(findInput(textured, "Subsurface").value == "0.80");
        CHECK_FALSE(textured.isJoined(MaterialNode::Surface, "Occlusion"));
        CHECK(hasWire(textured, {MaterialNode::BaseColorTexture, "Alpha", MaterialNode::Surface, "Cut-out"}));
    }

    TEST_CASE("Material graph: the alpha of the color texture gives a decal its shape")
    {
        MaterialFile material = makeTextured();
        material.surface = AlphaMode::Decal;
        material.opacity = 0.8f;
        material.subsurface = 0.5f;

        const MaterialGraph decal = MaterialGraph::make(material, false);
        CHECK(hasWire(decal, {MaterialNode::BaseColorTexture, "Alpha", MaterialNode::Surface, "Opacity"}));
        CHECK_FALSE(hasWire(decal, {MaterialNode::BaseColorTexture, "Alpha", MaterialNode::Surface, "Cut-out"}));
        CHECK(findInput(decal, "Opacity").value == "\xC3\x97 0.80");
        CHECK_FALSE(findInput(decal, "Glow").enabled);
        CHECK_FALSE(findInput(decal, "Subsurface").enabled);

        material.glow = math::Vec3(2.0f);
        material.glowTexture = AssetReference{{}, "wood/glow.png"};
        CHECK_FALSE(MaterialGraph::make(material, false).isJoined(MaterialNode::Surface, "Glow"));

        material.decalChanges.glow = true;
        const MaterialGraph neon = MaterialGraph::make(material, false);
        CHECK(findInput(neon, "Glow").enabled);
        CHECK(findInput(neon, "Glow").value == "\xC3\x97 2.00");
        CHECK(hasWire(neon, {MaterialNode::GlowTexture, "Color", MaterialNode::Surface, "Glow"}));

        material.baseColorTexture.reset();
        CHECK(findInput(MaterialGraph::make(material, false), "Opacity").value == "0.80");
    }

    TEST_CASE("Material document: a drag is one step back, and saving takes the mark away")
    {
        const TestFolder folder;
        MaterialDocument document;
        openMaterial(document, folder, MaterialFile{});
        CHECK_FALSE(document.hasChanges());

        for(int frame = 1; frame <= 10; ++frame)
        {
            setRoughness(document, 0.05f * static_cast<float>(frame) + 0.5f);
            document.endFrame(true);
        }

        document.endFrame(false);
        CHECK(document.getMaterial().roughness == 1.0f);
        CHECK(document.hasChanges());

        document.getHistory().undo();
        CHECK(document.getMaterial().roughness == 0.5f);
        CHECK_FALSE(document.hasChanges());

        document.getHistory().redo();
        REQUIRE(document.save());
        CHECK_FALSE(document.hasChanges());

        MaterialDocument reopened;
        REQUIRE(reopened.open(document.getPath()));
        CHECK(reopened.getMaterial().roughness == 1.0f);

        document.getHistory().undo();
        CHECK(document.hasChanges());
    }

    TEST_CASE("Surface numbers: a number in the box is the one in the material")
    {
        struct Share
        {
            SurfaceInput input{SurfaceInput::BaseColor};
            float MaterialFile::* value{nullptr};
        };

        constexpr std::array k_shares
        {
            Share{SurfaceInput::Roughness, &MaterialFile::roughness},
            Share{SurfaceInput::Metallic, &MaterialFile::metallic},
            Share{SurfaceInput::Occlusion, &MaterialFile::occlusion},
            Share{SurfaceInput::Subsurface, &MaterialFile::subsurface},
            Share{SurfaceInput::Opacity, &MaterialFile::opacity}
        };

        const TestFolder folder;
        MaterialDocument document;
        openMaterial(document, folder, MaterialFile{});

        for(const Share& share : k_shares)
        {
            CAPTURE(static_cast<int>(share.input));
            changeSurfaceNumber(document, share.input, 0.375f);
            document.endFrame(false);

            MaterialFile expected;
            expected.*share.value = 0.375f;
            CHECK(document.getMaterial() == expected);

            const std::optional<ui::NodeNumber> number = findSurfaceNumber(document, share.input);
            REQUIRE(number);
            CHECK(number->value == 0.375f);
            CHECK(number->min == 0.0f);
            CHECK(number->max == 1.0f);

            document.getHistory().undo();
            CHECK(document.getMaterial() == MaterialFile{});
        }

        for(const SurfaceInput input : {SurfaceInput::BaseColor, SurfaceInput::Normal, SurfaceInput::CutOut})
        {
            changeSurfaceNumber(document, input, 0.375f);
            CHECK(document.getMaterial() == MaterialFile{});
            CHECK_FALSE(findSurfaceNumber(document, input));
        }
    }

    TEST_CASE("Surface numbers: only glass and decals use the opacity, and a decal glows only when it is switched on")
    {
        MaterialFile material;

        for(const AlphaMode surface : {AlphaMode::Opaque, AlphaMode::Mask, AlphaMode::Translucent, AlphaMode::Decal})
        {
            const bool isDecal = surface == AlphaMode::Decal;
            material.surface = surface;
            CHECK(editor::isSurfaceInputUsed(material, SurfaceInput::Opacity) == (isDecal || surface == AlphaMode::Translucent));
            CHECK(editor::isSurfaceInputUsed(material, SurfaceInput::CutOut) == (surface == AlphaMode::Mask));
            CHECK(editor::isSurfaceInputUsed(material, SurfaceInput::Roughness));
            CHECK(editor::isSurfaceInputUsed(material, SurfaceInput::Glow) == !isDecal);
            CHECK(editor::isSurfaceInputUsed(material, SurfaceInput::Subsurface) == !isDecal);
        }

        material.decalChanges.glow = true;
        CHECK(editor::isSurfaceInputUsed(material, SurfaceInput::Glow));
        CHECK_FALSE(editor::isSurfaceInputUsed(material, SurfaceInput::Subsurface));
    }

    TEST_CASE("Material document: a glow keeps its color when it is dragged to nothing and back")
    {
        const TestFolder folder;
        MaterialFile material;
        material.glow = {2.0f, 1.0f, 0.0f};

        MaterialDocument document;
        openMaterial(document, folder, material);
        CHECK(document.getGlow().strength == 2.0f);
        CHECK(document.getGlow().color == math::Vec3(1.0f, 0.5f, 0.0f));

        for(const float strength : {1.0f, 0.0f, 0.0f, 4.0f})
        {
            changeSurfaceNumber(document, SurfaceInput::Glow, strength);
            CHECK(findSurfaceNumber(document, SurfaceInput::Glow)->value == strength);
            CHECK(document.getMaterial().glow == math::Vec3(1.0f, 0.5f, 0.0f) * strength);
            document.endFrame(true);
        }

        document.endFrame(false);
        document.getHistory().undo();
        CHECK(document.getMaterial() == material);
        CHECK(document.getGlow().strength == 2.0f);
        CHECK_FALSE(document.getHistory().canUndo());

        changeSurfaceNumber(document, SurfaceInput::Glow, 200.0f);
        CHECK(findSurfaceNumber(document, SurfaceInput::Glow)->speed == doctest::Approx(2.0f));

        openMaterial(document, folder, MaterialFile{});
        changeSurfaceNumber(document, SurfaceInput::Glow, 3.0f);
        CHECK(document.getMaterial().glow == math::Vec3(3.0f));
    }

    TEST_CASE("Material document: a glow color can be chosen before the glow has a strength")
    {
        const TestFolder folder;
        MaterialDocument document;
        openMaterial(document, folder, MaterialFile{});

        const math::Vec3 darkRed(0.5f, 0.0f, 0.0f);
        document.setGlow({darkRed, 0.0f});
        CHECK(document.getMaterial().glow == math::Vec3(0.0f));

        changeSurfaceNumber(document, SurfaceInput::Glow, 4.0f);
        CHECK(document.getMaterial().glow == darkRed * 4.0f);
        CHECK(document.getGlow().color == darkRed);
        CHECK(findSurfaceNumber(document, SurfaceInput::Glow)->value == 4.0f);
    }

    TEST_CASE("Material document: the color node comes and goes without touching anything else")
    {
        const TestFolder folder;
        MaterialFile material = makeTextured();
        material.color.a = 0.75f;

        MaterialDocument document;
        openMaterial(document, folder, material);
        CHECK_FALSE(document.hasColorNode());
        CHECK_FALSE(document.canRemove(MaterialNode::Color));

        document.addColorNode();
        document.endFrame(false);
        CHECK(document.hasColorNode());
        CHECK_FALSE(document.hasChanges());

        MaterialFile red = document.getMaterial();
        red.color = {1.0f, 0.0f, 0.0f, 0.75f};
        document.change("Change Color", red);
        document.endFrame(false);
        CHECK(document.hasChanges());

        document.remove(MaterialNode::Color);
        document.endFrame(false);
        CHECK_FALSE(document.hasColorNode());
        CHECK(document.getMaterial() == material);

        document.getHistory().undo();
        CHECK(document.hasColorNode());
        CHECK(document.getMaterial() == red);

        MaterialFile white = red;
        white.color = math::Vec4(editor::toLinear({255, 255, 255}), 0.75f);
        document.change("Change Color", white);
        CHECK(document.hasColorNode());
        CHECK_FALSE(document.hasChanges());

        openMaterial(document, folder, MaterialFile{});
        CHECK(document.hasColorNode());
        CHECK_FALSE(document.canRemove(MaterialNode::Color));
    }

    TEST_CASE("Material graph: an own texture wins over the one that holds all three")
    {
        MaterialFile material = makeTextured();
        material.metallicTexture = AssetReference{{}, "wood/metal.png"};

        const MaterialGraph both = MaterialGraph::make(material, false);
        CHECK(both.find(MaterialNode::PackedTexture));
        CHECK(hasWire(both, {MaterialNode::PackedTexture, "Roughness", MaterialNode::Surface, "Roughness"}));
        CHECK(hasWire(both, {MaterialNode::PackedTexture, "Occlusion", MaterialNode::Surface, "Occlusion"}));
        CHECK(hasWire(both, {MaterialNode::MetallicTexture, "Metallic", MaterialNode::Surface, "Metallic"}));
        CHECK_FALSE(hasWire(both, {MaterialNode::PackedTexture, "Metallic", MaterialNode::Surface, "Metallic"}));

        material.occlusionRoughnessMetalTexture.reset();
        material.roughness = 0.5f;
        const MaterialGraph alone = MaterialGraph::make(material, false);
        CHECK(findInput(alone, "Metallic").value.empty());
        CHECK(findInput(alone, "Roughness").value == "0.50");
        CHECK_FALSE(alone.isJoined(MaterialNode::Surface, "Roughness"));
        CHECK_FALSE(alone.isJoined(MaterialNode::Surface, "Occlusion"));

        material.metallic = 0.0f;
        const MaterialGraph off = MaterialGraph::make(material, false);
        CHECK(off.find(MaterialNode::MetallicTexture));
        CHECK_FALSE(off.isJoined(MaterialNode::Surface, "Metallic"));
        CHECK(findInput(off, "Metallic").value == "0.00");
    }

    TEST_CASE("Material document: a new texture is seen at once and leaves nothing behind")
    {
        const TestFolder folder;
        MaterialFile material;
        material.roughness = 0.2f;

        MaterialDocument document;
        openMaterial(document, folder, material);

        for(const MaterialNode node : editor::k_textureNodes)
        {
            CAPTURE(static_cast<int>(node));
            CHECK_FALSE(document.canRemove(node));

            document.setTexture(node, AssetReference{{}, "wood/first.png"});
            document.endFrame(false);
            CHECK(document.canRemove(node));

            const MaterialGraph graph = document.getGraph();
            CHECK(graph.find(node));
            CHECK(std::ranges::any_of(graph.wires, [node](const MaterialGraph::Wire& wire) { return wire.from == node && wire.to == MaterialNode::Surface; }));

            const MaterialFile added = document.getMaterial();
            document.setTexture(node, AssetReference{{}, "wood/second.png"});
            document.endFrame(false);
            CHECK(MaterialGraph::findTexture(document.getMaterial(), node)->lastPath == "wood/second.png");

            document.getHistory().undo();
            CHECK(document.getMaterial() == added);

            document.remove(node);
            document.endFrame(false);
            CHECK_FALSE(document.getGraph().find(node));
            document.getHistory().undo();
            CHECK(document.getMaterial() == added);

            document.getHistory().undo();
            CHECK(document.getMaterial() == material);
        }

        document.setTexture(MaterialNode::Surface, AssetReference{{}, "wood/first.png"});
        document.remove(MaterialNode::Surface);
        CHECK(document.getMaterial() == material);
    }

    TEST_CASE("Material document: numbers go back to normal when their texture goes away")
    {
        const TestFolder folder;
        const AssetReference texture{{}, "wood/texture.png"};

        MaterialDocument document;
        openMaterial(document, folder, MaterialFile{});

        document.setTexture(MaterialNode::PackedTexture, texture);
        CHECK(document.getMaterial().roughness == 1.0f);
        CHECK(document.getMaterial().metallic == 1.0f);

        document.setTexture(MaterialNode::RoughnessTexture, texture);
        setRoughness(document, 0.7f);
        document.setTexture(MaterialNode::RoughnessTexture, AssetReference{{}, "wood/other.png"});
        CHECK(document.getMaterial().roughness == 0.7f);

        document.remove(MaterialNode::PackedTexture);
        CHECK(document.getMaterial().roughness == 0.7f);
        CHECK(document.getMaterial().metallic == 0.0f);

        document.setTexture(MaterialNode::PackedTexture, texture);
        CHECK(document.getMaterial().roughness == 0.7f);
        CHECK(document.getMaterial().metallic == 1.0f);

        document.remove(MaterialNode::RoughnessTexture);
        CHECK(document.getMaterial().roughness == 1.0f);

        document.remove(MaterialNode::PackedTexture);
        CHECK(document.getMaterial() == MaterialFile{});

        document.setTexture(MaterialNode::GlowTexture, texture);
        CHECK(document.getMaterial().glow == math::Vec3(1.0f));
        document.remove(MaterialNode::GlowTexture);
        CHECK(document.getMaterial() == MaterialFile{});
    }

    TEST_CASE("Material document: the color stays when a color texture comes")
    {
        const TestFolder folder;
        const AssetReference texture{{}, "wood/color.png"};

        MaterialFile red;
        red.color = {1.0f, 0.0f, 0.0f, 1.0f};

        MaterialDocument document;
        openMaterial(document, folder, red);
        document.setTexture(MaterialNode::BaseColorTexture, texture);
        CHECK(document.hasColorNode());
        CHECK(document.getMaterial().color == red.color);
        CHECK(document.getGraph().find(MaterialNode::Multiply));

        openMaterial(document, folder, MaterialFile{});
        CHECK(document.hasColorNode());
        document.setTexture(MaterialNode::BaseColorTexture, texture);
        CHECK_FALSE(document.hasColorNode());
        CHECK_FALSE(document.getGraph().find(MaterialNode::Multiply));

        document.remove(MaterialNode::BaseColorTexture);
        CHECK(document.hasColorNode());
        CHECK(document.getMaterial() == MaterialFile{});
    }

    TEST_CASE("Material document: a file that changed on disk is only read again when nothing gets lost")
    {
        const TestFolder folder;
        MaterialDocument document;
        openMaterial(document, folder, MaterialFile{});
        CHECK_FALSE(document.refresh(document.getPath()));

        MaterialFile other;
        other.metallic = 1.0f;
        REQUIRE(saveMaterial(document.getPath(), other));

        setRoughness(document, 0.1f);
        document.endFrame(false);
        CHECK_FALSE(document.refresh(document.getPath()));
        CHECK(document.getMaterial().roughness == 0.1f);

        document.getHistory().undo();
        CHECK(document.refresh(document.getPath()));
        CHECK(document.getMaterial() == other);
    }

    TEST_CASE("Material document: a broken file is never written over")
    {
        const TestFolder folder;
        const std::filesystem::path path = folder.write("Broken.vlxmaterial", "no json");

        MaterialDocument document;
        CHECK_FALSE(document.open(path));
        setRoughness(document, 0.1f);
        document.addColorNode();
        document.setTexture(MaterialNode::NormalTexture, AssetReference{{}, "wood/normal.png"});

        CHECK_FALSE(document.hasChanges());
        CHECK_FALSE(document.save());
        CHECK(std::filesystem::file_size(path) == 7);
    }
} //namespace vlx::tests
