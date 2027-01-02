#ifndef VLX_ENGINE_FAR_WORLD_HPP
#define VLX_ENGINE_FAR_WORLD_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/assets/model_data.hpp"
#include "engine/cell_info.hpp"
#include "engine/cell_place.hpp"
#include "engine/placed_meshes.hpp"
#include "engine/streaming/file_streamer.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace vlx::engine
{
    class FarCache;
    struct FarMaterial;

    enum class FarUse
    {
        Shown,
        Prepared,
        Unused
    };

    struct FarCell
    {
        CellPlace place;
        math::AABB bounds;
        FilePlace file;
    };

    struct FarView
    {
        math::Vec3 position{0.0f};
        float errorPerMetre{0.0f};
        float error{0.0f};
        float farthest{0.0f};
    };

    struct FarResources
    {
        std::function<std::optional<std::vector<MaterialId>>(const std::vector<FarMaterial>&)> findMaterials;
        std::function<int64_t()> getFreeMemory;
        std::function<void()> freeMaterials;
    };

    struct FarStats
    {
        size_t shownCount{0};
        size_t loadedCount{0};
        size_t loadingCount{0};
        uint64_t bytes{0};
    };

    class FarWorld
    {
    public:
        struct Finished
        {
            CellPlace place;
            uint64_t round{0};
            assets::PackedMesh mesh;
            std::vector<MaterialId> materials;
        };

        FarWorld(FileStreamer& streamer, AssetStore& assets, FarResources resources);
        ~FarWorld();
        FarWorld(const FarWorld&) = delete;
        FarWorld& operator=(const FarWorld&) = delete;

        void open(const std::filesystem::path& cacheDirectory, assets::AssetId scene, const std::map<CellPlace, CellInfo>& cells);
        void open(const std::vector<FarCell>& cells);
        void close();
        void reload(const CellPlace& place);
        void reloadTooFine();

        void setEnabled(bool enabled);
        bool isEnabled() const;
        void setView(const FarView& view);
        void use(const CellPlace& place, FarUse use);
        void useNone();

        bool isShown(const CellPlace& place) const;
        bool isReady(const CellPlace& place) const;
        bool isMissing(const CellPlace& place) const;
        bool isBusy() const;
        bool isUsed() const;
        bool isComplete() const;
        size_t getCellCount() const;

        void update();
        std::optional<Finished> takeFinished();
        void complete(const Finished& finished, std::optional<Mesh> mesh);

        PlacedMeshes& getMeshes();
        FarStats getStats() const;

    private:
        struct Cell;

        struct Wanted
        {
            CellPlace place;
            float distance{0.0f};
            uint32_t level{0};
            bool isOnlyFiner{false};
        };

        Cell* find(const CellPlace& place) const;
        float getDistance(const CellPlace& place, const Cell& cell) const;
        uint32_t chooseLevel(float distance) const;
        bool hasRoom() const;
        std::optional<Wanted> findWanted(const CellPlace& place, const Cell& cell) const;

        void takeArrived();
        void freeDistant();
        void startLoading();
        void startLoading(const Wanted& wanted);
        void stopLoading();
        void removeMesh(Cell& cell);

        FileStreamer& m_streamer;
        AssetStore& m_assets;
        FarResources m_resources;
        PlacedMeshes m_meshes;

        std::unique_ptr<FarCache> m_cache;
        std::map<CellPlace, std::unique_ptr<Cell>> m_cells;
        std::vector<CellPlace> m_loading;
        std::optional<FarView> m_view;
        uint64_t m_round{0};
        bool m_isEnabled{true};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_FAR_WORLD_HPP
