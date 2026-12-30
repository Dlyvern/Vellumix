#include "engine/assets/shader_plan.hpp"

#include "assets/binary_file.hpp"

#include <algorithm>
#include <array>
#include <format>
#include <unordered_map>
#include <utility>

namespace vlx::engine::assets
{
    static bool isNormalTexture(const ShaderNode& node)
    {
        return node.type == ShaderNodeType::Texture && node.content == TextureContent::Normal;
    }

    static ShaderGraph sortInputs(ShaderGraph graph)
    {
        std::unordered_map<uint32_t, uint64_t> checksums;

        for(const uint32_t id : graph.sortUpTo(ShaderGraph::k_surface))
        {
            const ShaderNode& node = *graph.find(id);
            const ShaderNodeKind& kind = ShaderNodeKind::get(node.type);
            const std::array<uint32_t, 2> look{static_cast<uint32_t>(node.type), isNormalTexture(node)};
            std::vector<uint64_t> inputs;

            for(uint32_t pin = 0; pin < kind.inputs.size(); ++pin)
            {
                const std::optional<ShaderEnd> source = graph.findSource({id, pin});
                inputs.push_back(source ? addToChecksum(checksums.at(source->node), &source->pin, sizeof(source->pin)) : 0);
            }

            if(kind.canSwapInputs && inputs[1] < inputs[0])
            {
                const std::optional<ShaderEnd> first = graph.findSource({id, 0});
                const std::optional<ShaderEnd> second = graph.findSource({id, 1});
                graph.cut({id, 0});
                graph.cut({id, 1});
                std::swap(inputs[0], inputs[1]);

                if(second)
                    graph.join({*second, {id, 0}});

                if(first)
                    graph.join({*first, {id, 1}});
            }

            const uint64_t checksum = addToChecksum(0, look.data(), sizeof(look));
            checksums[id] = addToChecksum(checksum, inputs.data(), inputs.size() * sizeof(uint64_t));
        }

        return graph;
    }

    ShaderPlan::ShaderPlan(const ShaderGraph& graph)
    {
        addSteps(sortInputs(graph));
        describe();
    }

    void ShaderPlan::addSteps(const ShaderGraph& graph)
    {
        const std::unordered_map<uint32_t, ShaderValueType> results = graph.findResults();
        std::unordered_map<uint32_t, uint32_t> places;

        for(const uint32_t id : graph.sortUpTo(ShaderGraph::k_surface))
        {
            const ShaderNode& node = *graph.find(id);
            const ShaderNodeKind& kind = ShaderNodeKind::get(node.type);
            places[id] = static_cast<uint32_t>(m_steps.size());

            ShaderStep& step = m_steps.emplace_back();
            step.node = id;
            step.type = node.type;
            step.result = results.at(id);
            step.isNormalTexture = isNormalTexture(node);

            for(uint32_t pin = 0; pin < kind.inputs.size(); ++pin)
            {
                const std::optional<ShaderEnd> source = graph.findSource({id, pin});
                step.inputs.push_back(source ? std::optional(ShaderStep::Input{places.at(source->node), source->pin}) : std::nullopt);
            }

            if(!kind.hasValue)
                continue;

            step.value = static_cast<uint32_t>(m_valueNodes.size());
            m_valueNodes.push_back(id);
        }
    }

    void ShaderPlan::describe()
    {
        for(const ShaderStep& step : m_steps)
        {
            m_setup += ShaderNodeKind::get(step.type).key;

            if(step.isNormalTexture)
                m_setup += " normal";

            for(const std::optional<ShaderStep::Input>& input : step.inputs)
                m_setup += input ? std::format(" {}.{}", input->step, input->pin) : " -";

            m_setup += '\n';
        }
    }

    const std::vector<ShaderStep>& ShaderPlan::getSteps() const &
    {
        return m_steps;
    }

    std::vector<ShaderStep> ShaderPlan::getSteps() &&
    {
        return std::move(m_steps);
    }

    const std::vector<uint32_t>& ShaderPlan::getValueNodes() const &
    {
        return m_valueNodes;
    }

    std::vector<uint32_t> ShaderPlan::getValueNodes() &&
    {
        return std::move(m_valueNodes);
    }

    const std::string& ShaderPlan::getSetup() const &
    {
        return m_setup;
    }

    std::string ShaderPlan::getSetup() &&
    {
        return std::move(m_setup);
    }

    ShaderValueType ShaderPlan::getType(const ShaderStep::Input& input) const
    {
        const ShaderStep& step = m_steps[input.step];
        return ShaderNodeKind::get(step.type).outputs[input.pin].type.value_or(step.result);
    }
} //namespace vlx::engine::assets
