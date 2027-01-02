#ifndef VLX_ENGINE_ASSETS_SHADER_PLAN_HPP
#define VLX_ENGINE_ASSETS_SHADER_PLAN_HPP

#include "engine/assets/shader_graph.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_set>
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
        std::vector<std::optional<uint32_t>> inputValues;
        std::optional<uint32_t> value;
        bool isNormalTexture{false};
    };

    class ShaderPlan
    {
    public:
        struct Value
        {
            uint32_t node{0};
            std::optional<uint32_t> input;

            bool operator==(const Value&) const = default;
        };

        explicit ShaderPlan(const ShaderGraph& graph);

        const std::vector<ShaderStep>& getSteps() const &;
        std::vector<ShaderStep> getSteps() &&;
        const std::vector<Value>& getValues() const &;
        std::vector<Value> getValues() &&;
        const std::string& getSetup() const &;
        std::string getSetup() &&;
        ShaderValueType getType(const ShaderStep::Input& input) const;
        bool isJoined(SurfaceInput input) const;
        std::vector<uint32_t> findSteps(SurfaceInput input) const;
        bool usesTime() const;
        bool usesTime(SurfaceInput input) const;

    private:
        uint32_t addValue(const Value& value);
        void addSteps(const ShaderGraph& graph, const std::unordered_set<uint32_t>& swapped);
        void describe();

        std::vector<ShaderStep> m_steps;
        std::vector<Value> m_values;
        std::string m_setup;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_SHADER_PLAN_HPP
