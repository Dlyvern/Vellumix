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

    static std::unordered_set<uint32_t> sortInputs(ShaderGraph& graph)
    {
        std::unordered_set<uint32_t> swapped;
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
                swapped.insert(id);

                if(second)
                    graph.join({*second, {id, 0}});

                if(first)
                    graph.join({*first, {id, 1}});
            }

            const uint64_t checksum = addToChecksum(0, look.data(), sizeof(look));
            checksums[id] = addToChecksum(checksum, inputs.data(), inputs.size() * sizeof(uint64_t));
        }

        return swapped;
    }

    ShaderPlan::ShaderPlan(const ShaderGraph& graph)
    {
        ShaderGraph sorted = graph;
        const std::unordered_set<uint32_t> swapped = sortInputs(sorted);

        addSteps(sorted, swapped);
        describe();
    }

    uint32_t ShaderPlan::addValue(const Value& value)
    {
        m_values.push_back(value);
        return static_cast<uint32_t>(m_values.size() - 1);
    }

    void ShaderPlan::addSteps(const ShaderGraph& graph, const std::unordered_set<uint32_t>& swapped)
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

            if(kind.hasValue)
                step.value = addValue({id, std::nullopt});

            for(uint32_t pin = 0; pin < kind.inputs.size(); ++pin)
            {
                const std::optional<ShaderEnd> source = graph.findSource({id, pin});
                const bool hasNumber = !source && node.type != ShaderNodeType::Surface && kind.inputs[pin].hasNumber();
                const uint32_t shownPin = swapped.contains(id) ? 1 - pin : pin;

                step.inputs.push_back(source ? std::optional(ShaderStep::Input{places.at(source->node), source->pin}) : std::nullopt);
                step.inputValues.push_back(hasNumber ? std::optional(addValue({id, shownPin})) : std::nullopt);
            }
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

    const std::vector<ShaderPlan::Value>& ShaderPlan::getValues() const &
    {
        return m_values;
    }

    std::vector<ShaderPlan::Value> ShaderPlan::getValues() &&
    {
        return std::move(m_values);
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

    bool ShaderPlan::isJoined(SurfaceInput input) const
    {
        return m_steps.back().inputs[static_cast<uint32_t>(input)].has_value();
    }

    std::vector<uint32_t> ShaderPlan::findSteps(SurfaceInput input) const
    {
        std::vector<bool> isNeeded(m_steps.size());
        std::vector<uint32_t> found;

        if(const std::optional<ShaderStep::Input>& source = m_steps.back().inputs[static_cast<uint32_t>(input)])
            isNeeded[source->step] = true;

        for(size_t index = m_steps.size(); index-- > 0;)
        {
            if(!isNeeded[index])
                continue;

            found.push_back(static_cast<uint32_t>(index));

            for(const std::optional<ShaderStep::Input>& source : m_steps[index].inputs)
            {
                if(source)
                    isNeeded[source->step] = true;
            }
        }

        std::ranges::reverse(found);
        return found;
    }

    bool ShaderPlan::usesTime() const
    {
        return std::ranges::any_of(m_steps, [](const ShaderStep& step) { return step.type == ShaderNodeType::Time; });
    }

    bool ShaderPlan::usesTime(SurfaceInput input) const
    {
        return std::ranges::any_of(findSteps(input), [this](uint32_t index) { return m_steps[index].type == ShaderNodeType::Time; });
    }
} //namespace vlx::engine::assets
