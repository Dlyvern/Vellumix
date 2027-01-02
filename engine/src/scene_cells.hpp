#ifndef VLX_ENGINE_SCENE_CELLS_HPP
#define VLX_ENGINE_SCENE_CELLS_HPP

#include "engine/assets/asset_id.hpp"
#include "engine/components/saved_object.hpp"
#include "engine/scene_text.hpp"
#include "engine/world_settings.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <unordered_set>
#include <vector>

namespace vlx::engine
{
    struct SceneObject
    {
        nlohmann::json json;
        std::optional<size_t> parent;
        components::SavedObject saved;
        math::Vec3 position{0.0f};
        math::AABB bounds;
        bool knowsBounds{true};
        std::optional<math::AABB> shape;
        std::optional<assets::AssetId> model;
    };

    struct ArrangedObject
    {
        const nlohmann::json* json{nullptr};
        size_t part{0};
        std::optional<size_t> parent;
        std::optional<assets::AssetId> parentId;
        std::optional<components::SavedObject> saved;
    };

    struct ArrangedScene
    {
        std::vector<ArrangedObject> objects;
        std::optional<size_t> activeCamera;
        WorldSettings world;

        size_t countOrphans() const;
    };

    class SceneCells
    {
    public:
        static constexpr int k_formatVersion = 2;
        static constexpr int k_oneFileVersion = 1;

        struct Places
        {
            std::vector<std::optional<CellPlace>> cells;
            std::vector<bool> isSplit;
        };

        static Places findPlaces(std::span<const SceneObject> objects, const std::unordered_set<assets::AssetId>& keptGroups = {});
        static SceneText split(std::span<SceneObject> objects, const Places& places, std::optional<size_t> activeCamera, const WorldSettings& world = {});
        static ArrangedScene arrange(const nlohmann::json& scene);
        static ArrangedScene arrangeParts(std::span<const nlohmann::json* const> parts);
        static std::vector<bool> findSplit(const ArrangedScene& scene);
        static std::vector<double> findOrders(std::span<const std::optional<double>> orders, double lastOrder = std::numeric_limits<double>::lowest());

    private:
        static bool isGroup(const nlohmann::json& object);
        static bool isAlwaysLoaded(const nlohmann::json& object);

        static WorldSettings readWorld(const nlohmann::json& scene);
        static ArrangedScene arrangeOneFile(const nlohmann::json& scene);
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_CELLS_HPP
