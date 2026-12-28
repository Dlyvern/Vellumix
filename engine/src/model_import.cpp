#include "engine/model_import.hpp"

#include "engine/components/transform.hpp"

#include <optional>

namespace vlx::engine
{
    void ModelImport::setBounds(std::span<const assets::MeshInstance> instances, std::span<const math::AABB> meshBounds)
    {
        std::optional<math::AABB> merged;

        for(const assets::MeshInstance& instance : instances)
        {
            const components::Transform transform{instance.position, instance.rotation, instance.scale};
            const math::AABB box = math::transform(meshBounds[instance.meshIndex], transform.matrix());
            merged = merged ? math::merge(*merged, box) : box;
        }

        bounds = merged.value_or(math::AABB{});
    }
} //namespace vlx::engine
