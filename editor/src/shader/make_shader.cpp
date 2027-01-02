#include "shader/make_shader.hpp"

#include "vellumix/ui/node_view.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ranges>
#include <unordered_map>
#include <vector>

namespace vlx::editor
{
    using engine::assets::AssetReference;
    using engine::assets::MaterialFile;
    using engine::assets::ShaderEnd;
    using engine::assets::ShaderGraph;
    using engine::assets::ShaderLine;
    using engine::assets::ShaderNode;
    using engine::assets::ShaderNodeKind;
    using engine::assets::ShaderNodeType;
    using engine::assets::SurfaceInput;
    using engine::assets::TextureContent;
    using engine::assets::TextureOutput;

    static ShaderEnd addTexture(ShaderGraph& graph, const AssetReference& texture, TextureContent content, TextureOutput output)
    {
        const auto same = std::ranges::find_if(graph.getNodes(), [&](const ShaderNode& node) { return node.texture == texture && node.content == content; });

        if(same != graph.getNodes().end())
            return {same->id, static_cast<uint32_t>(output)};

        return {graph.add({.type = ShaderNodeType::Texture, .texture = texture, .content = content}), static_cast<uint32_t>(output)};
    }

    static ShaderEnd addColor(ShaderGraph& graph, const math::Vec3& color)
    {
        return {graph.add({.type = ShaderNodeType::Color, .color = color})};
    }

    static ShaderEnd addNumber(ShaderGraph& graph, float number)
    {
        return {graph.add({.type = ShaderNodeType::Number, .number = number})};
    }

    static ShaderEnd multiply(ShaderGraph& graph, const ShaderEnd& a, const ShaderEnd& b)
    {
        const uint32_t box = graph.add({.type = ShaderNodeType::Multiply});
        graph.join({a, {box, 0}});
        graph.join({b, {box, 1}});
        return {box};
    }

    static ShaderEnd multiplyColor(ShaderGraph& graph, const ShaderEnd& texture, const math::Vec3& color)
    {
        return color == math::Vec3(1.0f) ? texture : multiply(graph, addColor(graph, color), texture);
    }

    static ShaderEnd multiplyNumber(ShaderGraph& graph, const ShaderEnd& texture, float number)
    {
        return number == 1.0f ? texture : multiply(graph, addNumber(graph, number), texture);
    }

    static ShaderEnd weaken(ShaderGraph& graph, const ShaderEnd& texture, float amount)
    {
        if(amount == 1.0f)
            return texture;

        const ShaderEnd white = addNumber(graph, 1.0f);
        const ShaderEnd strength = addNumber(graph, amount);
        const uint32_t box = graph.add({.type = ShaderNodeType::Mix});
        graph.join({white, {box, 0}});
        graph.join({texture, {box, 1}});
        graph.join({strength, {box, 2}});
        return {box};
    }

    static math::Vec2 getBoxSize(const ShaderNode& node)
    {
        const ShaderNodeKind& kind = ShaderNodeKind::get(node.type);
        return {getBoxWidth(node.type), ui::NodeView::getBoxHeight(std::max(kind.inputs.size(), kind.outputs.size()))};
    }

    static void arrange(ShaderGraph& graph)
    {
        constexpr float k_columnGap = 46.0f;
        constexpr float k_rowGap = 10.0f;

        const std::vector<uint32_t> sorted = graph.sortUpTo(ShaderGraph::k_surface);
        std::unordered_map<uint32_t, size_t> places;
        size_t columnCount = 0;

        for(const uint32_t id : std::views::reverse(sorted))
        {
            for(const ShaderLine& line : graph.getLines())
            {
                if(line.to.node == id)
                    places[line.from.node] = std::max(places[line.from.node], places[id] + 1);
            }

            columnCount = std::max(columnCount, places[id] + 1);
        }

        const auto findTargetTop = [&graph](uint32_t id)
        {
            float top = std::numeric_limits<float>::max();

            for(const ShaderLine& line : graph.getLines())
            {
                if(line.from.node == id)
                    top = std::min(top, graph.find(line.to.node)->place.y);
            }

            return top;
        };

        const float middle = getBoxSize(*graph.find(ShaderGraph::k_surface)).y * 0.5f;
        float right = 0.0f;

        for(size_t column = 1; column < columnCount; ++column)
        {
            math::Vec2 size(0.0f, -k_rowGap);

            for(const uint32_t id : sorted)
            {
                if(places[id] != column)
                    continue;

                const math::Vec2 box = getBoxSize(*graph.find(id));
                size = {std::max(size.x, box.x), size.y + box.y + k_rowGap};
            }

            right -= k_columnGap;
            float top = column == 1 ? middle - size.y * 0.5f : std::numeric_limits<float>::lowest();

            for(const uint32_t id : sorted)
            {
                if(places[id] != column)
                    continue;

                if(column > 1)
                    top = std::max(top, findTargetTop(id));

                ShaderNode& node = *graph.find(id);
                const math::Vec2 box = getBoxSize(node);
                node.place = glm::round(math::Vec2(right - box.x, top));
                top += box.y + k_rowGap;
            }

            right -= size.x;
        }
    }

    ShaderGraph makeShader(const MaterialFile& material)
    {
        ShaderGraph graph;

        const auto join = [&graph](const ShaderEnd& from, SurfaceInput to) { graph.join({from, {ShaderGraph::k_surface, static_cast<uint32_t>(to)}}); };

        const auto findPart = [&](const std::optional<AssetReference>& own, TextureOutput output, float strength) -> std::optional<ShaderEnd>
        {
            const std::optional<AssetReference>& texture = own ? own : material.occlusionRoughnessMetalTexture;
            return texture && strength > 0.0f ? std::optional(addTexture(graph, *texture, TextureContent::Numbers, output)) : std::nullopt;
        };

        if(material.baseColorTexture)
            join(multiplyColor(graph, addTexture(graph, *material.baseColorTexture, TextureContent::Color, TextureOutput::Color), math::Vec3(material.color)), SurfaceInput::BaseColor);
        else
            join(addColor(graph, math::Vec3(material.color)), SurfaceInput::BaseColor);

        if(material.normalTexture)
            join(addTexture(graph, *material.normalTexture, TextureContent::Normal, TextureOutput::Color), SurfaceInput::Normal);

        if(const auto roughness = findPart(material.roughnessTexture, TextureOutput::Green, material.roughness))
            join(multiplyNumber(graph, *roughness, material.roughness), SurfaceInput::Roughness);

        if(const auto metallic = findPart(material.metallicTexture, TextureOutput::Blue, material.metallic))
            join(multiplyNumber(graph, *metallic, material.metallic), SurfaceInput::Metallic);

        if(const auto occlusion = findPart(material.occlusionTexture, TextureOutput::Red, material.occlusion))
            join(weaken(graph, *occlusion, material.occlusion), SurfaceInput::Occlusion);

        const float glowStrength = std::max({material.glow.r, material.glow.g, material.glow.b});

        if(material.glowTexture && glowStrength > 0.0f)
        {
            const ShaderEnd texture = addTexture(graph, *material.glowTexture, TextureContent::Color, TextureOutput::Color);
            join(multiplyNumber(graph, multiplyColor(graph, texture, material.glow / glowStrength), glowStrength), SurfaceInput::Glow);
        }

        if(material.surface == engine::assets::AlphaMode::Mask && material.baseColorTexture)
            join(multiplyNumber(graph, addTexture(graph, *material.baseColorTexture, TextureContent::Color, TextureOutput::Alpha), material.color.a), SurfaceInput::CutOut);

        if(material.surface == engine::assets::AlphaMode::Decal && material.baseColorTexture)
            join(multiplyNumber(graph, addTexture(graph, *material.baseColorTexture, TextureContent::Color, TextureOutput::Alpha), material.opacity), SurfaceInput::Opacity);

        arrange(graph);
        return graph;
    }

    float getBoxWidth(ShaderNodeType type)
    {
        constexpr float k_wide = 190.0f;
        constexpr float k_narrow = 150.0f;

        constexpr std::array k_wideBoxes{ShaderNodeType::Texture, ShaderNodeType::Surface, ShaderNodeType::Time, ShaderNodeType::MoveTexture, ShaderNodeType::Noise, ShaderNodeType::EdgeGlow};
        return std::ranges::find(k_wideBoxes, type) == k_wideBoxes.end() ? k_narrow : k_wide;
    }
} //namespace vlx::editor
