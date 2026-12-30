#ifndef VLX_ENGINE_ASSETS_SHADER_PLAN_HPP
#define VLX_ENGINE_ASSETS_SHADER_PLAN_HPP

#include "engine/assets/shader_graph.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace vlx::engine::assets
{
    struct ShaderStep
    {
        struct Input
        {
            uint32_t step{0};
            uint32_t pin{0};
        };

        uint32_t node{0};
        ShaderNodeType type{ShaderNodeType::Surface};
        ShaderValueType result{ShaderValueType::Number};
        std::vector<std::optional<Input>> inputs;
        std::optional<uint32_t> value;
        bool isNormalTexture{false};
    };

    class ShaderPlan
    {
    public:
        explicit ShaderPlan(const ShaderGraph& graph);

        const std::vector<ShaderStep>& getSteps() const &;
        std::vector<ShaderStep> getSteps() &&;
        const std::vector<uint32_t>& getValueNodes() const &;
        std::vector<uint32_t> getValueNodes() &&;
        const std::string& getSetup() const &;
        std::string getSetup() &&;
        ShaderValueType getType(const ShaderStep::Input& input) const;

    private:
        void addSteps(const ShaderGraph& graph);
        void describe();

        std::vector<ShaderStep> m_steps;
        std::vector<uint32_t> m_valueNodes;
        std::string m_setup;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_SHADER_PLAN_HPP
