#include "engine/assets/shader_graph.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace vlx::engine::assets
{
    static constexpr std::array k_surfaceInputs
    {
        ShaderPin{.key = "baseColor", .name = "Base color", .type = ShaderValueType::Color, .isShare = true},
        ShaderPin{.key = "normal", .name = "Normal", .type = ShaderValueType::Color},
        ShaderPin{.key = "roughness", .name = "Roughness", .type = ShaderValueType::Number, .isShare = true},
        ShaderPin{.key = "metallic", .name = "Metallic", .type = ShaderValueType::Number, .isShare = true},
        ShaderPin{.key = "occlusion", .name = "Occlusion", .type = ShaderValueType::Number, .isShare = true},
        ShaderPin{.key = "glow", .name = "Glow", .type = ShaderValueType::Color},
        ShaderPin{.key = "subsurface", .name = "Subsurface", .type = ShaderValueType::Number, .isShare = true},
        ShaderPin{.key = "cutOut", .name = "Cut-out", .type = ShaderValueType::Number, .ready = false, .isShare = true},
        ShaderPin{.key = "opacity", .name = "Opacity", .type = ShaderValueType::Number, .isShare = true}
    };

    static constexpr std::array k_textureOutputs
    {
        ShaderPin{"color", "Color", ShaderValueType::Color},
        ShaderPin{"red", "R", ShaderValueType::Number},
        ShaderPin{"green", "G", ShaderValueType::Number},
        ShaderPin{"blue", "B", ShaderValueType::Number},
        ShaderPin{"alpha", "Alpha", ShaderValueType::Number}
    };

    static constexpr std::array k_colorOutputs{ShaderPin{"color", "Color", ShaderValueType::Color}};
    static constexpr std::array k_numberOutputs{ShaderPin{"number", "Number", ShaderValueType::Number}};
    static constexpr std::array k_results{ShaderPin{"result", "Result", std::nullopt}};

    static constexpr std::array k_multiplyInputs{ShaderPin{"a", "A", std::nullopt, 1.0f}, ShaderPin{"b", "B", std::nullopt, 1.0f}};
    static constexpr std::array k_addInputs{ShaderPin{"a", "A", std::nullopt, 0.0f}, ShaderPin{"b", "B", std::nullopt, 0.0f}};

    static constexpr std::array k_mixInputs
    {
        ShaderPin{"a", "A", std::nullopt, 0.0f},
        ShaderPin{"b", "B", std::nullopt, 1.0f},
        ShaderPin{.key = "amount", .name = "Amount", .type = ShaderValueType::Number, .normalValue = 0.5f, .isShare = true}
    };

    static constexpr std::array k_kinds
    {
        ShaderNodeKind{ShaderNodeType::Surface, "surface", "Surface", k_surfaceInputs, {}},
        ShaderNodeKind{ShaderNodeType::Texture, "texture", "Texture", {}, k_textureOutputs, true},
        ShaderNodeKind{ShaderNodeType::Color, "color", "Color", {}, k_colorOutputs, true},
        ShaderNodeKind{ShaderNodeType::Number, "number", "Number", {}, k_numberOutputs, true},
        ShaderNodeKind{ShaderNodeType::Multiply, "multiply", "Multiply", k_multiplyInputs, k_results, false, true},
        ShaderNodeKind{ShaderNodeType::Add, "add", "Add", k_addInputs, k_results, false, true},
        ShaderNodeKind{ShaderNodeType::Mix, "mix", "Mix", k_mixInputs, k_results}
    };

    const ShaderNodeKind& ShaderNodeKind::get(ShaderNodeType type)
    {
        return k_kinds[static_cast<size_t>(type)];
    }

    const ShaderNodeKind* ShaderNodeKind::find(std::string_view key)
    {
        const auto found = std::ranges::find(k_kinds, key, &ShaderNodeKind::key);
        return found == k_kinds.end() ? nullptr : &*found;
    }

    ShaderGraph::ShaderGraph() : m_nodes(1)
    {

    }

    uint32_t ShaderGraph::add(ShaderNode node)
    {
        if(node.id == k_surface || find(node.id))
            node.id = std::ranges::max(m_nodes, {}, &ShaderNode::id).id + 1;

        m_nodes.push_back(std::move(node));
        return m_nodes.back().id;
    }

    void ShaderGraph::remove(uint32_t id)
    {
        if(id == k_surface)
            return;

        std::erase_if(m_lines, [id](const ShaderLine& line) { return line.from.node == id || line.to.node == id; });
        std::erase_if(m_nodes, [id](const ShaderNode& node) { return node.id == id; });
    }

    void ShaderGraph::join(const ShaderLine& line)
    {
        cut(line.to);
        m_lines.insert(std::ranges::lower_bound(m_lines, line.to, {}, &ShaderLine::to), line);
    }

    void ShaderGraph::cut(const ShaderEnd& input)
    {
        std::erase_if(m_lines, [&input](const ShaderLine& line) { return line.to == input; });
    }

    ShaderNode* ShaderGraph::find(uint32_t id)
    {
        const auto found = std::ranges::find(m_nodes, id, &ShaderNode::id);
        return found == m_nodes.end() ? nullptr : &*found;
    }

    const ShaderNode* ShaderGraph::find(uint32_t id) const
    {
        const auto found = std::ranges::find(m_nodes, id, &ShaderNode::id);
        return found == m_nodes.end() ? nullptr : &*found;
    }

    const std::vector<ShaderNode>& ShaderGraph::getNodes() const
    {
        return m_nodes;
    }

    const std::vector<ShaderLine>& ShaderGraph::getLines() const
    {
        return m_lines;
    }

    std::optional<ShaderEnd> ShaderGraph::findSource(const ShaderEnd& input) const
    {
        const auto line = std::ranges::find(m_lines, input, &ShaderLine::to);
        return line == m_lines.end() ? std::nullopt : std::optional(line->from);
    }

    bool ShaderGraph::isJoined(SurfaceInput input) const
    {
        return findSource({k_surface, static_cast<uint32_t>(input)}).has_value();
    }

    NumberRange ShaderGraph::findRange(const ShaderEnd& output) const
    {
        constexpr NumberRange k_free{-k_largestNumber, k_largestNumber};
        bool isUsed = false;

        for(const ShaderLine& line : m_lines)
        {
            if(line.from != output)
                continue;

            if(!ShaderNodeKind::get(find(line.to.node)->type).inputs[line.to.pin].isShare)
                return k_free;

            isUsed = true;
        }

        return isUsed ? NumberRange{} : k_free;
    }

    LineProblem ShaderGraph::check(const ShaderLine& line) const
    {
        const ShaderNode* from = find(line.from.node);
        const ShaderNode* to = find(line.to.node);

        if(!from || !to || line.from.pin >= ShaderNodeKind::get(from->type).outputs.size() || line.to.pin >= ShaderNodeKind::get(to->type).inputs.size())
            return LineProblem::Unknown;

        if(!ShaderNodeKind::get(to->type).inputs[line.to.pin].ready)
            return LineProblem::NotReady;

        const std::vector<uint32_t> before = sortUpTo(line.from.node);

        if(std::ranges::find(before, line.to.node) != before.end())
            return LineProblem::Circle;

        ShaderGraph changed = *this;
        changed.join(line);
        const std::unordered_map<uint32_t, ShaderValueType> results = changed.findResults();

        const bool fits = std::ranges::all_of(changed.m_lines, [&](const ShaderLine& other)
        {
            const ShaderNode& target = *changed.find(other.to.node);
            const bool wantsNumber = ShaderNodeKind::get(target.type).inputs[other.to.pin].type == ShaderValueType::Number;
            return !wantsNumber || findType(*changed.find(other.from.node), other.from.pin, results) == ShaderValueType::Number;
        });

        return fits ? LineProblem::None : LineProblem::ColorIntoNumber;
    }

    std::vector<uint32_t> ShaderGraph::sortUpTo(uint32_t id) const
    {
        struct Visit
        {
            uint32_t node{0};
            uint32_t nextInput{0};
        };

        std::vector<uint32_t> sorted;
        std::unordered_map<uint32_t, bool> known{{id, true}};
        std::vector<Visit> open{{id}};

        while(!open.empty())
        {
            Visit& visit = open.back();
            const ShaderNode* node = find(visit.node);

            if(!node || visit.nextInput >= ShaderNodeKind::get(node->type).inputs.size())
            {
                sorted.push_back(visit.node);
                open.pop_back();
                continue;
            }

            const std::optional<ShaderEnd> source = findSource({visit.node, visit.nextInput++});

            if(source && known.try_emplace(source->node, true).second)
                open.push_back({source->node});
        }

        return sorted;
    }

    std::unordered_map<uint32_t, ShaderValueType> ShaderGraph::findResults() const
    {
        std::unordered_map<uint32_t, ShaderValueType> results;

        for(const ShaderNode& start : m_nodes)
        {
            if(results.contains(start.id))
                continue;

            for(const uint32_t id : sortUpTo(start.id))
            {
                const ShaderNode& node = *find(id);
                const std::span<const ShaderPin> inputs = ShaderNodeKind::get(node.type).inputs;
                bool hasColor = false;

                for(uint32_t pin = 0; pin < inputs.size(); ++pin)
                {
                    const std::optional<ShaderEnd> source = inputs[pin].type ? std::nullopt : findSource({id, pin});
                    hasColor |= source && findType(*find(source->node), source->pin, results) == ShaderValueType::Color;
                }

                results[id] = hasColor ? ShaderValueType::Color : ShaderValueType::Number;
            }
        }

        return results;
    }

    ShaderValueType ShaderGraph::getType(const ShaderEnd& output) const
    {
        const ShaderNode* node = find(output.node);
        return node ? findType(*node, output.pin, findResults()) : ShaderValueType::Number;
    }

    ShaderValueType ShaderGraph::findType(const ShaderNode& node, uint32_t pin, const std::unordered_map<uint32_t, ShaderValueType>& results)
    {
        if(const std::optional<ShaderValueType> type = ShaderNodeKind::get(node.type).outputs[pin].type)
            return *type;

        const auto result = results.find(node.id);
        return result == results.end() ? ShaderValueType::Number : result->second;
    }
} //namespace vlx::engine::assets
