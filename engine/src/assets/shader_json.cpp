#include "assets/shader_json.hpp"

#include "assets/asset_json.hpp"
#include "json_number.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace vlx::engine::assets
{
    static constexpr JsonOptions<TextureContent, 3> k_contentOptions{{{"color", TextureContent::Color}, {"normal", TextureContent::Normal}, {"numbers", TextureContent::Numbers}}};
    static constexpr uint32_t k_largestId = 1000000;
    static constexpr float k_farthestPlace = 100000.0f;

    static math::Vec3 readBoxColor(const nlohmann::json& json)
    {
        return glm::clamp(readColor(json, "color", math::Vec3(1.0f)), math::Vec3(0.0f), math::Vec3(1.0f));
    }

    static float readBoxNumber(const nlohmann::json& json)
    {
        return std::clamp(json.value("number", 1.0f), -ShaderGraph::k_largestNumber, ShaderGraph::k_largestNumber);
    }

    static ShaderNode readNode(const nlohmann::json& json)
    {
        const std::string type = json.at("type").get<std::string>();
        const ShaderNodeKind* kind = ShaderNodeKind::find(type);

        if(!kind)
            throw std::runtime_error(std::format("unknown box '{}'", type));

        const auto place = json.value("place", std::array{0.0f, 0.0f});

        ShaderNode node;
        node.id = json.value("id", ShaderGraph::k_surface);
        node.type = kind->type;
        node.name = json.value("name", "");
        node.place = {std::clamp(place[0], -k_farthestPlace, k_farthestPlace), std::clamp(place[1], -k_farthestPlace, k_farthestPlace)};
        node.color = readBoxColor(json);
        node.number = readBoxNumber(json);
        node.content = readOption(json, "content", k_contentOptions).value_or(node.content);

        if(const auto texture = json.find("texture"); texture != json.end())
            node.texture = readReference(*texture);

        const nlohmann::json numbers = json.value("inputs", nlohmann::json::object());

        for(uint32_t pin = 0; pin < kind->inputs.size(); ++pin)
        {
            const auto number = numbers.find(kind->inputs[pin].key);

            if(number != numbers.end() && kind->inputs[pin].hasNumber())
                node.setInputNumber(pin, number->get<float>());
        }

        return node;
    }

    static void addNode(const ShaderNode& node, ShaderGraph& graph)
    {
        if(node.type == ShaderNodeType::Surface)
        {
            graph.find(ShaderGraph::k_surface)->place = node.place;
            return;
        }

        if(node.id == ShaderGraph::k_surface || node.id > k_largestId || graph.find(node.id))
            throw std::runtime_error(std::format("the box number {} is used twice or not possible", node.id));

        graph.add(node);
    }

    static std::optional<ShaderEnd> readEnd(const ShaderGraph& graph, std::string_view text, std::span<const ShaderPin> ShaderNodeKind::* side)
    {
        const size_t dot = text.find('.');

        if(dot == std::string_view::npos)
            return std::nullopt;

        const std::string_view name = text.substr(0, dot);
        ShaderEnd end;

        if(name != ShaderNodeKind::get(ShaderNodeType::Surface).key)
        {
            const auto [last, error] = std::from_chars(name.data(), name.data() + name.size(), end.node);

            if(error != std::errc{} || last != name.data() + name.size())
                return std::nullopt;
        }

        const ShaderNode* node = graph.find(end.node);

        if(!node)
            return std::nullopt;

        const std::span<const ShaderPin> pins = ShaderNodeKind::get(node->type).*side;
        const auto pin = std::ranges::find(pins, text.substr(dot + 1), &ShaderPin::key);

        if(pin == pins.end())
            return std::nullopt;

        end.pin = static_cast<uint32_t>(pin - pins.begin());
        return end;
    }

    static std::string writeEnd(const ShaderGraph& graph, const ShaderEnd& end, std::span<const ShaderPin> ShaderNodeKind::* side)
    {
        const ShaderNodeKind& kind = ShaderNodeKind::get(graph.find(end.node)->type);
        const std::string name = kind.type == ShaderNodeType::Surface ? std::string(kind.key) : std::to_string(end.node);
        return std::format("{}.{}", name, (kind.*side)[end.pin].key);
    }

    std::optional<ShaderGraph> readShader(const nlohmann::json& material)
    {
        const auto nodes = material.find("nodes");

        if(nodes == material.end())
            return std::nullopt;

        ShaderGraph graph;

        for(const nlohmann::json& node : *nodes)
            addNode(readNode(node), graph);

        for(const nlohmann::json& json : material.value("lines", nlohmann::json::array()))
        {
            const std::string from = json.value("from", "");
            const std::string to = json.value("to", "");
            const std::optional<ShaderEnd> output = readEnd(graph, from, &ShaderNodeKind::outputs);
            const std::optional<ShaderEnd> input = readEnd(graph, to, &ShaderNodeKind::inputs);

            if(output && input && graph.check({*output, *input}) == LineProblem::None)
                graph.join({*output, *input});
            else
                VLX_WARN("A line of a material does not fit and is left out: {} to {}", from, to);
        }

        return graph;
    }

    void writeShader(const ShaderGraph& graph, nlohmann::json& material)
    {
        nlohmann::json& nodes = material["nodes"] = nlohmann::json::array();
        nlohmann::json& lines = material["lines"] = nlohmann::json::array();

        for(const ShaderNode& node : graph.getNodes())
        {
            nlohmann::json& json = nodes.emplace_back();
            json["id"] = node.id;
            json["type"] = ShaderNodeKind::get(node.type).key;
            json["place"] = {toNumber(node.place.x), toNumber(node.place.y)};

            if(!node.name.empty())
                json["name"] = node.name;

            if(node.type == ShaderNodeType::Color)
                json["color"] = toJson(node.color);

            if(node.type == ShaderNodeType::Number)
                json["number"] = toNumber(node.number);

            for(const auto& [pin, number] : node.inputNumbers)
                json["inputs"][ShaderNodeKind::get(node.type).inputs[pin].key] = toNumber(number);

            if(node.type != ShaderNodeType::Texture)
                continue;

            json["content"] = getOptionText(node.content, k_contentOptions);

            if(node.texture)
                writeReference(*node.texture, json["texture"]);
        }

        for(const ShaderLine& line : graph.getLines())
            lines.push_back({{"from", writeEnd(graph, line.from, &ShaderNodeKind::outputs)}, {"to", writeEnd(graph, line.to, &ShaderNodeKind::inputs)}});
    }

    static std::optional<ShaderValue> readValue(const nlohmann::json& json)
    {
        if(json.contains("color"))
            return readBoxColor(json);

        if(json.contains("number"))
            return readBoxNumber(json);

        const auto texture = json.find("texture");
        const std::optional<AssetReference> reference = texture != json.end() ? readReference(*texture) : std::nullopt;
        return reference ? std::optional<ShaderValue>(*reference) : std::nullopt;
    }

    std::optional<MaterialParent> readParent(const nlohmann::json& material)
    {
        const auto file = material.find("parent");

        if(file == material.end())
            return std::nullopt;

        MaterialParent parent;
        parent.file = readReference(*file).value_or(AssetReference{});

        for(const nlohmann::json& json : material.value("changes", nlohmann::json::array()))
        {
            const std::string name = json.value("name", "");

            if(std::optional<ShaderValue> value = readValue(json))
                parent.changes.push_back({json.value("box", 0u), name, std::move(*value)});
            else
                VLX_WARN("A changed value of a child material can not be read and is left out: {}", name);
        }

        return parent;
    }

    void writeParent(const MaterialParent& parent, nlohmann::json& material)
    {
        writeReference(parent.file, material["parent"]);
        nlohmann::json& changes = material["changes"] = nlohmann::json::array();

        for(const MaterialParent::Change& change : parent.changes)
        {
            nlohmann::json& json = changes.emplace_back();
            json["box"] = change.box;
            json["name"] = change.name;

            if(const auto* color = std::get_if<math::Vec3>(&change.value))
                json["color"] = toJson(*color);
            else if(const auto* number = std::get_if<float>(&change.value))
                json["number"] = toNumber(*number);
            else
                writeReference(std::get<AssetReference>(change.value), json["texture"]);
        }
    }
} //namespace vlx::engine::assets
