#include "material_graph.hpp"

#include "surface_numbers.hpp"

#include "vellumix/math/math.hpp"

#include <algorithm>
#include <format>

namespace vlx::editor
{
    using engine::assets::AlphaMode;
    using engine::assets::AssetReference;
    using engine::assets::MaterialFile;

    MaterialGraph MaterialGraph::make(const MaterialFile& material, bool hasColorNode)
    {
        const bool hasTexture = material.baseColorTexture.has_value();
        const bool hasColor = hasColorNode || needsColorNode(material);
        const bool isCutOut = material.surface == AlphaMode::Mask;
        const bool isDecal = material.surface == AlphaMode::Decal;
        const bool hasOpacity = isDecal || material.surface == AlphaMode::Translucent;
        const bool hasSubsurface = !isDecal && material.subsurface > 0.0f;
        const bool hasGlow = isSurfaceInputUsed(material, engine::assets::SurfaceInput::Glow);
        const float glow = getGlowStrength(material);

        const auto formatFactor = [](float factor) { return factor == 1.0f ? std::string() : std::format("\xC3\x97 {:.2f}", factor); };
        const auto formatNumber = [&formatFactor](float number, bool isJoined) { return isJoined ? formatFactor(number) : std::format("{:.2f}", number); };

        const std::optional<MaterialNode> roughness = findSource(material, MaterialNode::RoughnessTexture);
        const std::optional<MaterialNode> metallic = material.metallic > 0.0f ? findSource(material, MaterialNode::MetallicTexture) : std::nullopt;
        const std::optional<MaterialNode> occlusion = material.occlusion > 0.0f ? findSource(material, MaterialNode::OcclusionTexture) : std::nullopt;
        const bool joinsGlow = hasGlow && material.glowTexture && glow > 0.0f;
        const bool joinsCutOut = isCutOut && hasTexture;
        const bool joinsOpacity = isDecal && hasTexture;

        MaterialGraph graph;
        graph.nodes.push_back({MaterialNode::Surface,
        {
            {"Base color"},
            {"Normal"},
            {"Roughness", formatNumber(material.roughness, roughness.has_value())},
            {"Metallic", formatNumber(material.metallic, metallic.has_value())},
            {"Occlusion", occlusion ? formatFactor(material.occlusion) : std::string(), occlusion.has_value()},
            {"Glow", hasGlow ? formatNumber(glow, joinsGlow) : std::string(), hasGlow},
            {"Cut-out", isCutOut && !hasTexture ? std::format("{:.2f}", material.color.a) : std::string(), isCutOut},
            {"Opacity", hasOpacity ? formatNumber(material.opacity, joinsOpacity) : std::string(), hasOpacity},
            {"Subsurface", hasSubsurface ? std::format("{:.2f}", material.subsurface) : std::string(), hasSubsurface}
        }, {}});

        if(hasTexture)
            graph.nodes.push_back({MaterialNode::BaseColorTexture, {}, {{"Color"}, {"Alpha"}}});

        if(material.normalTexture)
        {
            graph.nodes.push_back({MaterialNode::NormalTexture, {}, {{"Normal"}}});
            graph.wires.push_back({MaterialNode::NormalTexture, "Normal", MaterialNode::Surface, "Normal"});
        }

        if(material.occlusionRoughnessMetalTexture)
            graph.nodes.push_back({MaterialNode::PackedTexture, {}, {{"Occlusion"}, {"Roughness"}, {"Metallic"}}});

        const auto addShare = [&](MaterialNode own, const char* name, std::optional<MaterialNode> source)
        {
            if(findTexture(material, own))
                graph.nodes.push_back({own, {}, {{name}}});

            if(source)
                graph.wires.push_back({*source, name, MaterialNode::Surface, name});
        };

        addShare(MaterialNode::RoughnessTexture, "Roughness", roughness);
        addShare(MaterialNode::MetallicTexture, "Metallic", metallic);
        addShare(MaterialNode::OcclusionTexture, "Occlusion", occlusion);

        if(material.glowTexture)
            graph.nodes.push_back({MaterialNode::GlowTexture, {}, {{"Color"}}});

        if(joinsGlow)
            graph.wires.push_back({MaterialNode::GlowTexture, "Color", MaterialNode::Surface, "Glow"});

        if(joinsCutOut)
            graph.wires.push_back({MaterialNode::BaseColorTexture, "Alpha", MaterialNode::Surface, "Cut-out"});

        if(joinsOpacity)
            graph.wires.push_back({MaterialNode::BaseColorTexture, "Alpha", MaterialNode::Surface, "Opacity"});

        if(hasColor)
            graph.nodes.push_back({MaterialNode::Color, {}, {{"Color"}}});

        if(hasColor && hasTexture)
        {
            graph.nodes.push_back({MaterialNode::Multiply, {{"A"}, {"B"}}, {{"Result"}}});
            graph.wires.push_back({MaterialNode::Color, "Color", MaterialNode::Multiply, "A"});
            graph.wires.push_back({MaterialNode::BaseColorTexture, "Color", MaterialNode::Multiply, "B"});
            graph.wires.push_back({MaterialNode::Multiply, "Result", MaterialNode::Surface, "Base color"});
        }
        else
        {
            graph.wires.push_back({hasColor ? MaterialNode::Color : MaterialNode::BaseColorTexture, "Color", MaterialNode::Surface, "Base color"});
        }

        return graph;
    }

    bool MaterialGraph::needsColorNode(const MaterialFile& material)
    {
        return !material.baseColorTexture || math::Vec3(material.color) != math::Vec3(1.0f);
    }

    MaterialGraph::TextureMember MaterialGraph::findTextureMember(MaterialNode node)
    {
        switch(node)
        {
            case MaterialNode::BaseColorTexture: return &MaterialFile::baseColorTexture;
            case MaterialNode::NormalTexture: return &MaterialFile::normalTexture;
            case MaterialNode::PackedTexture: return &MaterialFile::occlusionRoughnessMetalTexture;
            case MaterialNode::OcclusionTexture: return &MaterialFile::occlusionTexture;
            case MaterialNode::RoughnessTexture: return &MaterialFile::roughnessTexture;
            case MaterialNode::MetallicTexture: return &MaterialFile::metallicTexture;
            case MaterialNode::GlowTexture: return &MaterialFile::glowTexture;
            default: return nullptr;
        }
    }

    std::optional<MaterialNode> MaterialGraph::findSource(const MaterialFile& material, MaterialNode ownTexture)
    {
        if(findTexture(material, ownTexture))
            return ownTexture;

        return material.occlusionRoughnessMetalTexture ? std::optional(MaterialNode::PackedTexture) : std::nullopt;
    }

    std::optional<AssetReference> MaterialGraph::findTexture(const MaterialFile& material, MaterialNode node)
    {
        const TextureMember member = findTextureMember(node);
        return member ? material.*member : std::nullopt;
    }

    float MaterialGraph::getGlowStrength(const MaterialFile& material)
    {
        return std::max({material.glow.r, material.glow.g, material.glow.b});
    }

    const MaterialGraph::Node* MaterialGraph::find(MaterialNode kind) const
    {
        const auto found = std::ranges::find(nodes, kind, &Node::kind);
        return found == nodes.end() ? nullptr : &*found;
    }

    bool MaterialGraph::isJoined(MaterialNode node, const std::string& input) const
    {
        return std::ranges::any_of(wires, [&](const Wire& wire) { return wire.to == node && wire.input == input; });
    }
} //namespace vlx::editor
