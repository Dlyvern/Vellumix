#include "engine/assets/shader_graph.hpp"

#include "vellumix/core/text.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <format>
#include <utility>

namespace vlx::engine::assets
{
    static constexpr NumberRange k_share{0.0f, 1.0f};

    static constexpr std::array k_surfaceInputs
    {
        ShaderPin{.key = "baseColor", .name = "Base color", .type = ShaderValueType::Color, .range = k_share},
        ShaderPin{.key = "normal", .name = "Normal", .type = ShaderValueType::Color},
        ShaderPin{.key = "roughness", .name = "Roughness", .type = ShaderValueType::Number, .range = k_share},
        ShaderPin{.key = "metallic", .name = "Metallic", .type = ShaderValueType::Number, .range = k_share},
        ShaderPin{.key = "occlusion", .name = "Occlusion", .type = ShaderValueType::Number, .range = k_share},
        ShaderPin{.key = "glow", .name = "Glow", .type = ShaderValueType::Color},
        ShaderPin{.key = "subsurface", .name = "Subsurface", .type = ShaderValueType::Number, .range = k_share},
        ShaderPin{.key = "cutOut", .name = "Cut-out", .type = ShaderValueType::Number, .range = k_share},
        ShaderPin{.key = "opacity", .name = "Opacity", .type = ShaderValueType::Number, .range = k_share}
    };

    static constexpr std::array k_textureInputs{ShaderPin{"place", "Place", ShaderValueType::Place}};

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
        ShaderPin{.key = "amount", .name = "Amount", .type = ShaderValueType::Number, .normalValue = 0.5f, .range = k_share}
    };

    static constexpr std::array k_timeInputs{ShaderPin{"speed", "Speed", ShaderValueType::Number, 1.0f}};
    static constexpr std::array k_timeOutputs{ShaderPin{"seconds", "Seconds", ShaderValueType::Number}, ShaderPin{"wave", "Wave", ShaderValueType::Number}};

    static constexpr std::array k_moveTextureInputs
    {
        ShaderPin{"sideways", "Sideways", ShaderValueType::Number},
        ShaderPin{"upAndDown", "Up and down", ShaderValueType::Number},
        ShaderPin{"repeat", "Repeat", ShaderValueType::Number, 1.0f}
    };

    static constexpr std::array k_moveTextureOutputs{ShaderPin{"place", "Place", ShaderValueType::Place}};

    static constexpr std::array k_noiseInputs
    {
        ShaderPin{.key = "size", .name = "Size", .type = ShaderValueType::Number, .normalValue = 0.25f, .range = NumberRange{0.01f, 100.0f}},
        ShaderPin{"place", "Place", ShaderValueType::Place}
    };

    static constexpr std::array k_noiseOutputs{ShaderPin{"noise", "Noise", ShaderValueType::Number}};
    static constexpr std::array k_edgeGlowInputs{ShaderPin{.key = "sharpness", .name = "Sharpness", .type = ShaderValueType::Number, .normalValue = 3.0f, .range = NumberRange{0.0f, 100.0f}, .dragSpeed = 0.02f}};
    static constexpr std::array k_edgeGlowOutputs{ShaderPin{"edge", "Edge", ShaderValueType::Number}};

    static constexpr std::array k_kinds
    {
        ShaderNodeKind{ShaderNodeType::Surface, "surface", "Surface", k_surfaceInputs, {}},
        ShaderNodeKind{ShaderNodeType::Texture, "texture", "Texture", k_textureInputs, k_textureOutputs, true},
        ShaderNodeKind{ShaderNodeType::Color, "color", "Color", {}, k_colorOutputs, true},
        ShaderNodeKind{ShaderNodeType::Number, "number", "Number", {}, k_numberOutputs, true},
        ShaderNodeKind{ShaderNodeType::Multiply, "multiply", "Multiply", k_multiplyInputs, k_results, false, true},
        ShaderNodeKind{ShaderNodeType::Add, "add", "Add", k_addInputs, k_results, false, true},
        ShaderNodeKind{ShaderNodeType::Mix, "mix", "Mix", k_mixInputs, k_results},
        ShaderNodeKind{ShaderNodeType::Time, "time", "Time", k_timeInputs, k_timeOutputs},
        ShaderNodeKind{ShaderNodeType::MoveTexture, "moveTexture", "Move Texture", k_moveTextureInputs, k_moveTextureOutputs},
        ShaderNodeKind{ShaderNodeType::Noise, "noise", "Noise", k_noiseInputs, k_noiseOutputs},
        ShaderNodeKind{ShaderNodeType::EdgeGlow, "edgeGlow", "Edge Glow", k_edgeGlowInputs, k_edgeGlowOutputs}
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

    bool ShaderPin::hasNumber() const
    {
        return type != ShaderValueType::Place;
    }

    NumberRange ShaderPin::getRange() const
    {
        return range.value_or(NumberRange{-ShaderGraph::k_largestNumber, ShaderGraph::k_largestNumber});
    }

    void ShaderNode::setInputNumber(uint32_t input, float value)
    {
        const ShaderPin& pin = ShaderNodeKind::get(type).inputs[input];
        const NumberRange range = pin.getRange();

        if(value == pin.normalValue)
            inputNumbers.erase(input);
        else
            inputNumbers[input] = std::clamp(value, range.min, range.max);
    }

    float ShaderNode::getInputNumber(uint32_t input) const
    {
        const auto found = inputNumbers.find(input);
        return found == inputNumbers.end() ? ShaderNodeKind::get(type).inputs[input].normalValue : found->second;
    }

    bool ShaderNode::accepts(const ShaderValue& value) const
    {
        switch(type)
        {
            case ShaderNodeType::Number: return std::holds_alternative<float>(value);
            case ShaderNodeType::Color: return std::holds_alternative<math::Vec3>(value);
            case ShaderNodeType::Texture: return std::holds_alternative<AssetReference>(value);
            default: return false;
        }
    }

    void ShaderNode::setValue(const ShaderValue& value)
    {
        if(!accepts(value))
            return;

        if(const auto* newNumber = std::get_if<float>(&value))
            number = *newNumber;
        else if(const auto* newColor = std::get_if<math::Vec3>(&value))
            color = *newColor;
        else
            texture = std::get<AssetReference>(value);
    }

    ShaderGraph::ShaderGraph() : m_nodes(1)
    {

    }

    uint32_t ShaderGraph::add(ShaderNode node)
    {
        if(node.id == k_surface || find(node.id))
            node.id = std::ranges::max(m_nodes, {}, &ShaderNode::id).id + 1;

        const uint32_t id = node.id;
        const std::string name = node.name;
        m_nodes.push_back(std::move(node));
        setName(id, name);
        return id;
    }

    void ShaderGraph::remove(uint32_t id)
    {
        if(id == k_surface)
            return;

        std::erase_if(m_lines, [id](const ShaderLine& line) { return line.from.node == id || line.to.node == id; });
        std::erase_if(m_nodes, [id](const ShaderNode& node) { return node.id == id; });
    }

    void ShaderGraph::setName(uint32_t id, std::string_view name)
    {
        ShaderNode* node = find(id);

        if(node)
            node->name = ShaderNodeKind::get(node->type).hasValue ? makeFreeName(id, core::trim(name)) : std::string();
    }

    std::string ShaderGraph::makeFreeName(uint32_t id, std::string_view name) const
    {
        const auto isUsed = [this, id](const std::string& text)
        {
            return std::ranges::any_of(m_nodes, [&](const ShaderNode& node) { return node.id != id && node.name == text; });
        };

        std::string result(name);

        for(uint32_t number = 2; !result.empty() && isUsed(result); ++number)
            result = std::format("{} {}", name, number);

        return result;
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

    ShaderNode* ShaderGraph::findNamed(std::string_view name)
    {
        const auto found = name.empty() ? m_nodes.end() : std::ranges::find(m_nodes, name, &ShaderNode::name);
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
        std::optional<NumberRange> widest;

        for(const ShaderLine& line : m_lines)
        {
            if(line.from != output)
                continue;

            const NumberRange range = ShaderNodeKind::get(find(line.to.node)->type).inputs[line.to.pin].getRange();
            widest = widest ? NumberRange{std::min(widest->min, range.min), std::max(widest->max, range.max)} : range;
        }

        return widest.value_or(NumberRange{-k_largestNumber, k_largestNumber});
    }

    float ShaderGraph::findSmallestRepeat(uint32_t texture) const
    {
        const std::optional<ShaderEnd> place = findSource({texture, static_cast<uint32_t>(TextureInput::Place)});

        if(!place)
            return 1.0f;

        constexpr auto k_repeat = static_cast<uint32_t>(MoveTextureInput::Repeat);
        const std::optional<ShaderEnd> source = findSource({place->node, k_repeat});

        if(!source)
            return std::abs(find(place->node)->getInputNumber(k_repeat));

        const ShaderNode& number = *find(source->node);
        return number.type == ShaderNodeType::Number ? std::abs(number.number) : 0.0f;
    }

    std::optional<uint32_t> ShaderGraph::findCutOutTexture() const
    {
        const std::optional<ShaderEnd> source = findSource({k_surface, static_cast<uint32_t>(SurfaceInput::CutOut)});
        const bool isAlpha = source && source->pin == static_cast<uint32_t>(TextureOutput::Alpha) && find(source->node)->type == ShaderNodeType::Texture;
        return isAlpha ? std::optional(source->node) : std::nullopt;
    }

    LineProblem ShaderGraph::check(const ShaderLine& line) const
    {
        const ShaderNode* from = find(line.from.node);
        const ShaderNode* to = find(line.to.node);

        if(!from || !to || line.from.pin >= ShaderNodeKind::get(from->type).outputs.size() || line.to.pin >= ShaderNodeKind::get(to->type).inputs.size())
            return LineProblem::Unknown;

        const std::vector<uint32_t> before = sortUpTo(line.from.node);

        if(std::ranges::find(before, line.to.node) != before.end())
            return LineProblem::Circle;

        ShaderGraph changed = *this;
        changed.join(line);
        const std::unordered_map<uint32_t, ShaderValueType> results = changed.findResults();

        for(const ShaderLine& other : changed.m_lines)
        {
            const std::optional<ShaderValueType> wanted = ShaderNodeKind::get(changed.find(other.to.node)->type).inputs[other.to.pin].type;
            const ShaderValueType type = findType(*changed.find(other.from.node), other.from.pin, results);

            if((wanted == ShaderValueType::Place) != (type == ShaderValueType::Place))
                return type == ShaderValueType::Place ? LineProblem::PlaceIntoOther : LineProblem::NeedsPlace;

            if(wanted == ShaderValueType::Number && type == ShaderValueType::Color)
                return LineProblem::ColorIntoNumber;
        }

        return LineProblem::None;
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
