#ifndef VLX_EDITOR_SHADER_WRITER_HPP
#define VLX_EDITOR_SHADER_WRITER_HPP

#include "engine/assets/shader_plan.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    class ShaderWriter
    {
    public:
        explicit ShaderWriter(const engine::assets::ShaderPlan& plan);

        const std::string& getText() const;
        std::optional<uint32_t> findStep(uint32_t line) const;

    private:
        static std::string readNumber(uint32_t value);
        static const char* getType(const engine::assets::ShaderStep& step);
        static const char* getPart(engine::assets::ShaderNodeType type, uint32_t pin);

        void addLine(std::string_view text, std::optional<uint32_t> step = std::nullopt);
        void addStep(uint32_t index);
        void addSurface(uint32_t index);
        void addCutOut();
        void addInputs();

        std::string readInput(const engine::assets::ShaderStep& step, uint32_t pin, engine::assets::ShaderValueType wanted) const;
        std::string calculate(const engine::assets::ShaderStep& step) const;

        const engine::assets::ShaderPlan& m_plan;
        std::string m_text;
        std::vector<std::optional<uint32_t>> m_lineSteps;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_SHADER_WRITER_HPP
