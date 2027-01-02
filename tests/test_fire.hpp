#ifndef VLX_TESTS_TEST_FIRE_HPP
#define VLX_TESTS_TEST_FIRE_HPP

#include "engine/assets/asset_reference.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/shader_graph.hpp"

#include <doctest/doctest.h>

#include <cstdint>
#include <string_view>

namespace vlx::tests
{
    inline engine::assets::MaterialFile makeFire()
    {
        using engine::assets::AssetReference;
        using engine::assets::ShaderGraph;
        using engine::assets::ShaderNodeType;
        using engine::assets::SurfaceInput;

        engine::assets::MaterialFile fire;
        fire.roughness = 0.3f;

        ShaderGraph& graph = fire.shader.emplace();
        const auto join = [&graph](uint32_t box, SurfaceInput input) { graph.join({{box}, {ShaderGraph::k_surface, static_cast<uint32_t>(input)}}); };

        join(graph.add({.type = ShaderNodeType::Color, .name = "Fire color", .color = {1.0f, 0.5f, 0.0f}}), SurfaceInput::Glow);
        join(graph.add({.type = ShaderNodeType::Number, .name = "Dissolve", .number = 0.25f}), SurfaceInput::Roughness);
        join(graph.add({.type = ShaderNodeType::Texture, .name = "Bark", .texture = AssetReference{{}, "bark.tga"}}), SurfaceInput::BaseColor);
        return fire;
    }

    inline engine::assets::ShaderNode getBox(engine::assets::MaterialFile material, std::string_view name)
    {
        REQUIRE(material.shader);
        const engine::assets::ShaderNode* box = material.shader->findNamed(name);
        REQUIRE(box);
        return *box;
    }

    inline engine::assets::MaterialFile makeChild(const engine::assets::MaterialFile& parent, const engine::assets::AssetReference& file, const math::Vec3& fireColor)
    {
        engine::assets::MaterialParent link{.file = file};
        link.change(getBox(parent, "Fire color"), fireColor);
        return engine::assets::makeChildMaterial(parent, link);
    }
} //namespace vlx::tests

#endif //VLX_TESTS_TEST_FIRE_HPP
