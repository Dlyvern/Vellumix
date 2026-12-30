#include "shader/shader_writer.hpp"

#include <array>
#include <format>
#include <utility>

namespace vlx::editor
{
    using engine::assets::ShaderNodeKind;
    using engine::assets::ShaderNodeType;
    using engine::assets::ShaderPlan;
    using engine::assets::ShaderStep;
    using engine::assets::ShaderValueType;
    using engine::assets::SurfaceInput;

    ShaderWriter::ShaderWriter(const ShaderPlan& plan) : m_plan(plan)
    {
        addLine("MaterialInputs loadMaterialInputs(MaterialData material, vec2 uv)");
        addLine("{");
        addLine("    MaterialInputs inputs = makePlainInputs(material);");

        for(uint32_t index = 0; index < plan.getSteps().size(); ++index)
            addStep(index);

        addLine("    return limitInputs(inputs);");
        addLine("}");
    }

    const std::string& ShaderWriter::getText() const
    {
        return m_text;
    }

    std::optional<uint32_t> ShaderWriter::findStep(uint32_t line) const
    {
        return line > 0 && line <= m_lineSteps.size() ? m_lineSteps[line - 1] : std::nullopt;
    }

    void ShaderWriter::addLine(std::string_view text, std::optional<uint32_t> step)
    {
        m_text += text;
        m_text += '\n';
        m_lineSteps.push_back(step);
    }

    void ShaderWriter::addStep(uint32_t index)
    {
        const ShaderStep& step = m_plan.getSteps()[index];

        if(step.type == ShaderNodeType::Surface)
        {
            addSurface(index);
            return;
        }

        const char* type = step.result == ShaderValueType::Color ? "vec3" : "float";

        if(step.type == ShaderNodeType::Texture)
            type = "vec4";
        else if(step.type == ShaderNodeType::Color)
            type = "vec3";

        addLine(std::format("    {} box{} = {};", type, index, calculate(step)), index);
    }

    void ShaderWriter::addSurface(uint32_t index)
    {
        constexpr std::array<std::pair<SurfaceInput, const char*>, 8> k_targets
        {{
            {SurfaceInput::BaseColor, "baseColor ="},
            {SurfaceInput::Normal, "normal ="},
            {SurfaceInput::Roughness, "roughness ="},
            {SurfaceInput::Metallic, "metallic ="},
            {SurfaceInput::Occlusion, "occlusion ="},
            {SurfaceInput::Glow, "emissive = material.glowBrightness *"},
            {SurfaceInput::Subsurface, "subsurface = material.subsurfaceColor *"},
            {SurfaceInput::Opacity, "opacity ="}
        }};

        const ShaderStep& step = m_plan.getSteps()[index];
        const std::span<const engine::assets::ShaderPin> pins = ShaderNodeKind::get(step.type).inputs;

        for(const auto& [input, target] : k_targets)
        {
            const auto pin = static_cast<uint32_t>(input);

            if(!step.inputs[pin])
                continue;

            addLine(std::format("    inputs.{} {};", target, readInput(step, pin, *pins[pin].type)), index);

            if(input == SurfaceInput::Normal)
                addLine("    inputs.hasNormal = true;", index);
        }
    }

    std::string ShaderWriter::readInput(const ShaderStep& step, uint32_t pin, ShaderValueType wanted) const
    {
        const std::optional<ShaderStep::Input>& input = step.inputs[pin];
        const bool wantsColor = wanted == ShaderValueType::Color;

        if(!input)
        {
            const float value = ShaderNodeKind::get(step.type).inputs[pin].normalValue;
            return wantsColor ? std::format("vec3({:.3f})", value) : std::format("{:.3f}", value);
        }

        constexpr std::array k_textureParts{".rgb", ".r", ".g", ".b", ".a"};
        std::string text = std::format("box{}", input->step);

        if(m_plan.getSteps()[input->step].type == ShaderNodeType::Texture)
            text += k_textureParts[input->pin];

        return wantsColor && m_plan.getType(*input) == ShaderValueType::Number ? std::format("vec3({})", text) : text;
    }

    std::string ShaderWriter::calculate(const ShaderStep& step) const
    {
        const auto read = [&](uint32_t pin) { return readInput(step, pin, step.result); };

        switch(step.type)
        {
            case ShaderNodeType::Texture: return std::format("{}(loadBoxValue(material, {}), uv)", step.isNormalTexture ? "readNormalTexture" : "readTexture", *step.value);
            case ShaderNodeType::Color: return std::format("readColor(loadBoxValue(material, {}))", *step.value);
            case ShaderNodeType::Number: return std::format("readNumber(loadBoxValue(material, {}))", *step.value);
            case ShaderNodeType::Multiply: return std::format("{} * {}", read(0), read(1));
            case ShaderNodeType::Add: return std::format("{} + {}", read(0), read(1));
            case ShaderNodeType::Mix: return std::format("mixBoxes({}, {}, {})", read(0), read(1), readInput(step, 2, ShaderValueType::Number));
            case ShaderNodeType::Surface: break;
        }

        return {};
    }
} //namespace vlx::editor
