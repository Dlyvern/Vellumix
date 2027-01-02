#include "shader/shader_writer.hpp"

#include <array>
#include <format>
#include <set>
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
        if(!plan.isJoined(SurfaceInput::CutOut))
        {
            addInputs();
            return;
        }

        addCutOut();
        addLine("#ifndef VLX_ONLY_CUT_OUT");
        addInputs();
        addLine("#endif");
    }

    void ShaderWriter::addCutOut()
    {
        const auto surface = static_cast<uint32_t>(m_plan.getSteps().size() - 1);

        addLine("#define VLX_BOXES_CUT_OUT");
        addLine("float findCutOut(MaterialData material, vec2 uv)");
        addLine("{");

        for(const uint32_t index : m_plan.findSteps(SurfaceInput::CutOut))
            addStep(index);

        addLine(std::format("    return {};", readInput(m_plan.getSteps()[surface], static_cast<uint32_t>(SurfaceInput::CutOut), ShaderValueType::Number)), surface);
        addLine("}");
    }

    void ShaderWriter::addInputs()
    {
        const auto surface = static_cast<uint32_t>(m_plan.getSteps().size() - 1);
        std::set<uint32_t> used;

        for(uint32_t pin = 0; pin < m_plan.getSteps()[surface].inputs.size(); ++pin)
        {
            const auto input = static_cast<SurfaceInput>(pin);

            if(input == SurfaceInput::CutOut)
                continue;

            const std::vector<uint32_t> steps = m_plan.findSteps(input);
            used.insert(steps.begin(), steps.end());
        }

        addLine("MaterialInputs loadMaterialInputs(MaterialData material, vec2 uv)");
        addLine("{");
        addLine("    MaterialInputs inputs = makePlainInputs(material);");

        for(const uint32_t index : used)
            addStep(index);

        addSurface(surface);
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
        addLine(std::format("    {} box{} = {};", getType(step), index, calculate(step)), index);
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

    std::string ShaderWriter::readNumber(uint32_t value)
    {
        return std::format("readNumber(loadBoxValue(material, {}))", value);
    }

    const char* ShaderWriter::getType(const ShaderStep& step)
    {
        switch(step.type)
        {
            case ShaderNodeType::Texture: return "vec4";
            case ShaderNodeType::Color: return "vec3";
            case ShaderNodeType::Time: return "vec2";
            case ShaderNodeType::MoveTexture: return "TexturePlace";
            default: return step.result == ShaderValueType::Color ? "vec3" : "float";
        }
    }

    const char* ShaderWriter::getPart(ShaderNodeType type, uint32_t pin)
    {
        constexpr std::array k_textureParts{".rgb", ".r", ".g", ".b", ".a"};
        constexpr std::array k_timeParts{".x", ".y"};

        switch(type)
        {
            case ShaderNodeType::Texture: return k_textureParts[pin];
            case ShaderNodeType::Time: return k_timeParts[pin];
            default: return "";
        }
    }

    std::string ShaderWriter::readInput(const ShaderStep& step, uint32_t pin, ShaderValueType wanted) const
    {
        const std::optional<ShaderStep::Input>& input = step.inputs[pin];
        const bool wantsColor = wanted == ShaderValueType::Color;

        if(!input && wanted == ShaderValueType::Place)
            return "TexturePlace(uv, 1.0)";

        if(!input)
        {
            const std::string number = readNumber(*step.inputValues[pin]);
            return wantsColor ? std::format("vec3({})", number) : number;
        }

        const std::string text = std::format("box{}{}", input->step, getPart(m_plan.getSteps()[input->step].type, input->pin));
        return wantsColor && m_plan.getType(*input) == ShaderValueType::Number ? std::format("vec3({})", text) : text;
    }

    std::string ShaderWriter::calculate(const ShaderStep& step) const
    {
        const auto read = [&](uint32_t pin) { return readInput(step, pin, ShaderNodeKind::get(step.type).inputs[pin].type.value_or(step.result)); };

        switch(step.type)
        {
            case ShaderNodeType::Texture: return std::format("{}(loadBoxValue(material, {}), {})", step.isNormalTexture ? "readNormalTexture" : "readTexture", *step.value, read(0));
            case ShaderNodeType::Color: return std::format("readColor(loadBoxValue(material, {}))", *step.value);
            case ShaderNodeType::Number: return readNumber(*step.value);
            case ShaderNodeType::Multiply: return std::format("{} * {}", read(0), read(1));
            case ShaderNodeType::Add: return std::format("{} + {}", read(0), read(1));
            case ShaderNodeType::Mix: return std::format("mixBoxes({}, {}, {})", read(0), read(1), read(2));
            case ShaderNodeType::Time: return std::format("runTime({})", read(0));
            case ShaderNodeType::MoveTexture: return std::format("moveTexture(uv, {}, {}, {})", read(0), read(1), read(2));
            case ShaderNodeType::Noise: return std::format("makeNoise({}, {}, findUvStep(uv))", read(0), read(1));
            case ShaderNodeType::EdgeGlow: return std::format("makeEdgeGlow({})", read(0));
            case ShaderNodeType::Surface: break;
        }

        return {};
    }
} //namespace vlx::editor
