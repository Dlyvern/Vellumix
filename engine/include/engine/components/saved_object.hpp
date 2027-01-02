#ifndef VLX_ENGINE_COMPONENTS_SAVED_OBJECT_HPP
#define VLX_ENGINE_COMPONENTS_SAVED_OBJECT_HPP

#include "engine/assets/asset_id.hpp"
#include "engine/cell_place.hpp"

#include <optional>

namespace vlx::engine::components
{
    struct SavedObject
    {
        assets::AssetId id;
        double order{0.0};
        std::optional<CellPlace> cell;

        bool operator==(const SavedObject&) const = default;
    };
} //namespace vlx::engine::components

#endif //VLX_ENGINE_COMPONENTS_SAVED_OBJECT_HPP
