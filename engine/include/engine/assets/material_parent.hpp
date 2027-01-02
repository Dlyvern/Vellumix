#ifndef VLX_ENGINE_ASSETS_MATERIAL_PARENT_HPP
#define VLX_ENGINE_ASSETS_MATERIAL_PARENT_HPP

#include "engine/assets/asset_reference.hpp"
#include "engine/assets/shader_graph.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::engine::assets
{
    struct MaterialParent
    {
        struct Change
        {
            uint32_t box{0};
            std::string name;
            ShaderValue value;

            bool operator==(const Change&) const = default;
        };

        AssetReference file;
        std::vector<Change> changes;

        void change(const ShaderNode& box, const ShaderValue& value);
        void reset(std::string_view name);
        bool isChanged(const ShaderNode& box) const;
        void applyTo(ShaderGraph& graph);

        bool operator==(const MaterialParent&) const = default;

    private:
        bool hasChange(std::string_view name) const;
        ShaderNode* findBox(const Change& change, ShaderGraph& graph) const;
    };
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_MATERIAL_PARENT_HPP
