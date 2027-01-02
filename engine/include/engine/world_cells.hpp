#ifndef VLX_ENGINE_WORLD_CELLS_HPP
#define VLX_ENGINE_WORLD_CELLS_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/cell_info.hpp"
#include "engine/cell_place.hpp"
#include "engine/played_world.hpp"
#include "engine/scene.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "engine/world_settings.hpp"

#include "vellumix/math/math.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vlx::engine
{
    enum class FarUse;
    class FarWorld;
    class SceneWriter;
    struct ArrangedObject;
    struct ArrangedScene;
    struct WrittenScene;

    struct SceneMeshes
    {
        std::function<MeshId(Primitive)> loadPrimitive;
        std::function<void(std::span<const assets::AssetId>)> loadModels;
        std::function<void()> cancelLoading;
        std::function<void(std::span<const Entity>)> loadFor;
        std::function<bool(Entity)> isLoadingFor;
        FarWorld* farWorld{nullptr};
    };

    struct CellStatus
    {
        CellPlace place;
        CellState state{CellState::Unloaded};
        const CellInfo* info{nullptr};
    };

    struct WorldStart
    {
        std::vector<CellStatus> cells;
        std::optional<math::Mat4> camera;
    };

    class WorldCells
    {
    public:
        using ChooseCells = std::function<std::vector<CellPlace>(const WorldStart&)>;

        WorldCells(FileStreamer& streamer, const AssetStore& assets, const assets::AssetDatabase& database, SceneMeshes meshes);
        ~WorldCells();
        WorldCells(const WorldCells&) = delete;
        WorldCells& operator=(const WorldCells&) = delete;

        void setScene(Scene* scene);
        void startNew();
        bool open(const std::filesystem::path& path, const ChooseCells& choose = {});
        bool save(const std::filesystem::path& path);
        bool isModified() const;

        void load(std::span<const CellPlace> places, const math::Vec3& viewer = math::Vec3(0.0f));
        void unload(std::span<const CellPlace> places);
        void update();
        void finish();

        bool isBusy() const;
        bool isComplete() const;
        std::vector<CellStatus> getCells() const;
        CellState getState(const CellPlace& place) const;
        std::vector<PlayedCell> findPlayedCells() const;
        uint64_t getRevision() const;

        bool takeUnloaded();
        const std::vector<CellPlace>& getRefused() const;
        const std::vector<CellPlace>& getDamaged() const;

    private:
        using Clock = std::chrono::steady_clock;

        struct Cell;
        struct Content;

        struct Saved
        {
            Entity entity;
            size_t hash{0};
            std::optional<CellPlace> place;
        };

        static std::unique_ptr<Content> readContent(std::span<const std::byte> bytes, const std::string& name);

        void findMissingInfo(const ArrangedScene& arranged, std::span<const CellPlace> places);
        void startLoading(const CellPlace& place, Cell& cell, float distance);
        void advance(Clock::time_point end);
        bool continueLoading(const CellPlace& place, Cell& cell, Clock::time_point end);
        void addObject(const CellPlace& place, Cell& cell, const ArrangedObject& object);
        void loadMeshes(std::span<const Entity> entities) const;

        bool isChanged(const CellPlace& place, const Cell& cell) const;
        bool isOwnChild(const CellPlace& place, Entity child) const;
        void removeObjects(Cell& cell);

        void finishObjects(const CellPlace& place, Cell& cell);
        void updatePresentCells(bool isReassigned = false);
        void updateFarWorld();
        FarUse findFarUse(const CellPlace& place, const Cell& cell) const;
        bool canUnload(const CellPlace& place, Clock::time_point end) const;

        double findLastOrder() const;
        std::unordered_set<assets::AssetId> findKeptGroups() const;
        std::vector<CellPlace> findTouched(const WrittenScene& written, std::span<const std::optional<CellPlace>> places, const std::vector<bool>& isSplit) const;
        void remember(const WrittenScene& written);

        FileStreamer& m_streamer;
        SceneMeshes m_meshes;
        std::unique_ptr<SceneWriter> m_writer;
        Scene* m_scene{nullptr};

        std::filesystem::path m_folder;
        std::map<CellPlace, std::unique_ptr<Cell>> m_cells;
        std::vector<CellPlace> m_busy;
        std::vector<Entity> m_added;

        std::unordered_map<assets::AssetId, Saved> m_saved;
        std::unordered_map<assets::AssetId, math::Mat4> m_groups;
        std::optional<assets::AssetId> m_savedCamera;
        WorldSettings m_savedWorld;

        uint64_t m_revision{0};
        bool m_unloaded{false};
        bool m_hasNewCells{true};
        std::vector<CellPlace> m_refused;
        std::vector<CellPlace> m_damaged;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_WORLD_CELLS_HPP
