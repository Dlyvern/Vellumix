#ifndef VLX_ENGINE_PLAYED_WORLD_HPP
#define VLX_ENGINE_PLAYED_WORLD_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/asset_id.hpp"
#include "engine/cell_info.hpp"
#include "engine/cell_place.hpp"
#include "engine/scene.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "engine/when_missing.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    enum class FarUse;
    class FarWorld;
    struct CellContent;

    struct CellObject
    {
        Entity source;
        std::optional<size_t> parent;
        std::optional<assets::AssetId> group;
        Primitive primitive{Primitive::None};
        bool isTop{false};
        bool isGroup{false};
    };

    struct PlayedCell
    {
        CellPlace place;
        FilePlace file;
        std::vector<CellObject> objects;
        std::optional<math::AABB> bounds;
    };

    struct PlayedModels
    {
        std::function<MeshId(Primitive)> loadPrimitive;
        std::function<void(std::span<const Entity>)> loadFor;
        std::function<bool(Entity)> isLoadingFor;
        FarWorld* farWorld{nullptr};
    };

    class PlayedWorld
    {
    public:
        PlayedWorld(FileStreamer& streamer, PlayedModels models);
        ~PlayedWorld();
        PlayedWorld(const PlayedWorld&) = delete;
        PlayedWorld& operator=(const PlayedWorld&) = delete;

        void setDistanceShare(float share);
        void setWhenMissing(WhenMissing whenMissing);

        void start(Scene& scene, std::vector<PlayedCell> cells, const math::Vec3& viewer);
        void stop();
        void update(const math::Vec3& viewer);

        bool isReady(const math::Vec3& viewer) const;
        bool isWaiting(const math::Vec3& viewer) const;
        bool isBusy() const;

        float getLoadDistance() const;
        std::map<CellPlace, CellState> getCells() const;
        uint64_t getRevision() const;

    private:
        using Clock = std::chrono::steady_clock;

        struct Cell;
        struct Part;

        static std::vector<Part> findParts(std::span<const CellObject> objects);

        float getNearDistance() const;
        bool isFar(const math::Vec3& position) const;

        void chooseCells();
        void setState(Cell& cell, CellState state);
        void startReading();
        void addObjects(Clock::time_point end);
        bool continueLoading(Cell& cell, Clock::time_point end);
        bool takeContent(Cell& cell);
        Entity addPart(const Cell& cell, const Part& part, std::vector<Entity>& added);

        void removeObjects(Clock::time_point end);
        bool continueUnloading(Cell& cell, Clock::time_point end);
        void removeLost();
        bool canLeave(const Cell& cell, const Part& part) const;

        void finishObjects();
        void updatePresentCells();

        void startFarWorld();
        void updateFarWorld();
        FarUse findFarUse(const Cell& cell) const;
        bool canUnload(const Cell& cell) const;
        bool isWaitingToLeave(const Cell& cell) const;
        void setHidden(Cell& cell, bool isHidden);

        FileStreamer& m_streamer;
        PlayedModels m_models;
        float m_distanceShare{1.0f};
        WhenMissing m_whenMissing{WhenMissing::Wait};

        Scene* m_scene{nullptr};
        math::Vec3 m_viewer{0.0f};
        std::vector<std::unique_ptr<Cell>> m_cells;
        std::vector<Cell*> m_busy;
        std::unordered_map<assets::AssetId, Entity> m_groups;
        size_t m_checkedCell{0};
        size_t m_checkedPart{0};
        uint64_t m_revision{0};
        bool m_hasNewCells{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PLAYED_WORLD_HPP
