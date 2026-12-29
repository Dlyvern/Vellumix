#ifndef VLX_EDITOR_MATERIAL_GRAPH_HPP
#define VLX_EDITOR_MATERIAL_GRAPH_HPP

#include "engine/assets/asset_reference.hpp"
#include "engine/assets/material_file.hpp"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace vlx::editor
{
    enum class MaterialNode
    {
        Surface,
        BaseColorTexture,
        NormalTexture,
        PackedTexture,
        OcclusionTexture,
        RoughnessTexture,
        MetallicTexture,
        GlowTexture,
        Color,
        Multiply
    };

    inline constexpr std::array k_textureNodes
    {
        MaterialNode::BaseColorTexture,
        MaterialNode::NormalTexture,
        MaterialNode::RoughnessTexture,
        MaterialNode::MetallicTexture,
        MaterialNode::OcclusionTexture,
        MaterialNode::PackedTexture,
        MaterialNode::GlowTexture
    };

    struct MaterialGraph
    {
        struct Pin
        {
            std::string name;
            std::string value;
            bool enabled{true};

            bool operator==(const Pin&) const = default;
        };

        struct Node
        {
            MaterialNode kind{MaterialNode::Surface};
            std::vector<Pin> inputs;
            std::vector<Pin> outputs;

            bool operator==(const Node&) const = default;
        };

        struct Wire
        {
            MaterialNode from{MaterialNode::Surface};
            std::string output;
            MaterialNode to{MaterialNode::Surface};
            std::string input;

            bool operator==(const Wire&) const = default;
        };

        using TextureMember = std::optional<engine::assets::AssetReference> engine::assets::MaterialFile::*;

        std::vector<Node> nodes;
        std::vector<Wire> wires;

        static MaterialGraph make(const engine::assets::MaterialFile& material, bool hasColorNode);
        static bool needsColorNode(const engine::assets::MaterialFile& material);
        static TextureMember findTextureMember(MaterialNode node);
        static std::optional<MaterialNode> findSource(const engine::assets::MaterialFile& material, MaterialNode ownTexture);
        static std::optional<engine::assets::AssetReference> findTexture(const engine::assets::MaterialFile& material, MaterialNode node);
        static float getGlowStrength(const engine::assets::MaterialFile& material);

        const Node* find(MaterialNode kind) const;
        bool isJoined(MaterialNode node, const std::string& input) const;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MATERIAL_GRAPH_HPP
