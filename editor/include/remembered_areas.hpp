#ifndef VLX_EDITOR_REMEMBERED_AREAS_HPP
#define VLX_EDITOR_REMEMBERED_AREAS_HPP

#include "engine/assets/asset_id.hpp"
#include "engine/cell_place.hpp"

#include "vellumix/math/math.hpp"

#include <filesystem>
#include <optional>
#include <vector>

namespace vlx::editor
{
    struct WorldView
    {
        math::Vec3 position{0.0f};
        float yaw{0.0f};
        float pitch{0.0f};

        bool operator==(const WorldView&) const = default;
    };

    struct RememberedArea
    {
        std::vector<engine::CellPlace> cells;
        WorldView view;

        bool operator==(const RememberedArea&) const = default;
    };

    class RememberedAreas
    {
    public:
        explicit RememberedAreas(std::filesystem::path file);

        std::optional<RememberedArea> find(engine::assets::AssetId scene) const;
        void remember(engine::assets::AssetId scene, const RememberedArea& area) const;

    private:
        std::filesystem::path m_file;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_REMEMBERED_AREAS_HPP
