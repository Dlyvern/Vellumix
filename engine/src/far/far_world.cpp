#include "engine/far_world.hpp"

#include "far/far_cache.hpp"
#include "far/far_levels.hpp"
#include "far/far_maker.hpp"
#include "far/far_object.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <span>
#include <tuple>
#include <utility>

namespace vlx::engine
{
    static constexpr float k_loadAhead = CellPlace::k_size;
    static constexpr float k_keepBehind = 3.0f * CellPlace::k_size;

    struct FarWorld::Cell
    {
        FilePlace file;
        math::AABB bounds;
        bool hasBounds{false};
        FarUse use{FarUse::Shown};
        bool isEmpty{false};
        bool hasNothing{false};
        bool isOutdated{false};

        PlacedId placed;
        MeshId mesh;
        std::optional<uint32_t> level;
        uint64_t bytes{0};

        uint32_t nextLevel{0};
        StreamRequest<FarVersion> request;
        std::optional<FarVersion> version;
        bool isLoading{false};

        void setBounds(const math::AABB& newBounds)
        {
            bounds = newBounds;
            hasBounds = bounds.min != bounds.max;
        }
    };

    FarWorld::FarWorld(FileStreamer& streamer, AssetStore& assets, FarResources resources) : m_streamer(streamer), m_assets(assets), m_resources(std::move(resources))
    {

    }

    FarWorld::~FarWorld() = default;

    void FarWorld::open(const std::filesystem::path& cacheDirectory, assets::AssetId scene, const std::map<CellPlace, CellInfo>& cells)
    {
        FarCache cache(cacheDirectory, scene);

        if(!m_cache || m_cache->getFolder() != cache.getFolder())
        {
            close();
            m_cache = std::make_unique<FarCache>(std::move(cache));
        }

        std::erase_if(m_cells, [&](auto& entry)
        {
            if(cells.contains(entry.first))
                return false;

            removeMesh(*entry.second);
            std::erase(m_loading, entry.first);
            return true;
        });

        for(const auto& [place, info] : cells)
        {
            std::unique_ptr<Cell>& cell = m_cells[place];

            if(!cell)
                cell = std::make_unique<Cell>();

            cell->file = {m_cache->getFile(place)};
            cell->setBounds(info.bounds);
        }
    }

    void FarWorld::open(const std::vector<FarCell>& cells)
    {
        close();

        for(const FarCell& ready : cells)
        {
            auto cell = std::make_unique<Cell>();
            cell->file = ready.file;
            cell->setBounds(ready.bounds);
            m_cells.insert_or_assign(ready.place, std::move(cell));
        }
    }

    void FarWorld::close()
    {
        stopLoading();

        for(const auto& [place, cell] : m_cells)
            removeMesh(*cell);

        m_cells.clear();
        m_cache.reset();

        if(m_resources.freeMaterials)
            m_resources.freeMaterials();
    }

    void FarWorld::reload(const CellPlace& place)
    {
        Cell* cell = find(place);

        if(!cell)
            return;

        cell->isEmpty = false;
        cell->hasNothing = false;
        cell->isOutdated = true;
    }

    void FarWorld::reloadTooFine()
    {
        if(!m_view)
            return;

        for(const auto& [place, cell] : m_cells)
        {
            const std::optional<uint32_t> level = cell->isLoading ? cell->nextLevel : cell->level;

            if(level && *level < chooseLevel(getDistance(place, *cell)))
                cell->isOutdated = true;
        }
    }

    void FarWorld::setEnabled(bool enabled)
    {
        if(std::exchange(m_isEnabled, enabled) == enabled || enabled)
            return;

        stopLoading();

        for(const auto& [place, cell] : m_cells)
            removeMesh(*cell);
    }

    bool FarWorld::isEnabled() const
    {
        return m_isEnabled;
    }

    void FarWorld::setView(const FarView& view)
    {
        m_view = view;
    }

    void FarWorld::use(const CellPlace& place, FarUse use)
    {
        if(Cell* cell = find(place); cell && std::exchange(cell->use, use) != use)
            m_meshes.setVisible(cell->placed, use == FarUse::Shown);
    }

    void FarWorld::useNone()
    {
        for(const auto& [place, cell] : m_cells)
            use(place, FarUse::Unused);
    }

    bool FarWorld::isShown(const CellPlace& place) const
    {
        const Cell* cell = find(place);
        return cell && cell->use == FarUse::Shown && cell->placed.valid();
    }

    bool FarWorld::isReady(const CellPlace& place) const
    {
        const Cell* cell = find(place);

        if(!cell || !m_isEnabled || !m_view || cell->isEmpty || cell->placed.valid())
            return true;

        return getDistance(place, *cell) > m_view->farthest + k_loadAhead;
    }

    bool FarWorld::isMissing(const CellPlace& place) const
    {
        const Cell* cell = find(place);
        return !cell || !m_isEnabled || cell->use != FarUse::Shown || !(cell->placed.valid() || cell->hasNothing);
    }

    bool FarWorld::isBusy() const
    {
        return !m_loading.empty();
    }

    bool FarWorld::isUsed() const
    {
        return m_isEnabled && std::ranges::any_of(m_cells, [](const auto& entry) { return entry.second->use != FarUse::Unused; });
    }

    bool FarWorld::isComplete() const
    {
        if(!isUsed())
            return true;

        if(!m_view || !m_loading.empty())
            return false;

        const bool getsFiner = hasRoom();

        return std::ranges::none_of(m_cells, [&](const auto& entry)
        {
            const std::optional<Wanted> wanted = findWanted(entry.first, *entry.second);
            return wanted && (getsFiner || !wanted->isOnlyFiner);
        });
    }

    size_t FarWorld::getCellCount() const
    {
        return m_cells.size();
    }

    void FarWorld::update()
    {
        takeArrived();

        if(!m_isEnabled || !m_view)
            return;

        freeDistant();
        startLoading();
    }

    std::optional<FarWorld::Finished> FarWorld::takeFinished()
    {
        for(const CellPlace& place : m_loading)
        {
            Cell& cell = *find(place);

            if(!cell.version)
                continue;

            std::optional<std::vector<MaterialId>> materials = m_resources.findMaterials(cell.version->materials);

            if(!materials)
                continue;

            Finished finished{place, m_round, std::move(cell.version->mesh), std::move(*materials)};
            cell.version.reset();
            return finished;
        }

        return std::nullopt;
    }

    void FarWorld::complete(const Finished& finished, std::optional<Mesh> mesh)
    {
        Cell* cell = finished.round == m_round ? find(finished.place) : nullptr;

        if(!cell || !cell->isLoading)
            return;

        cell->isLoading = false;
        std::erase(m_loading, finished.place);

        if(mesh)
        {
            removeMesh(*cell);
            cell->bytes = GeometrySize::of(finished.mesh).getBytes();
            cell->mesh = m_assets.add(std::move(*mesh));
            cell->placed = m_meshes.add({cell->mesh, math::translate(math::identity(), FarMaker::getOrigin(finished.place)), cell->use == FarUse::Shown});
        }

        cell->isEmpty = !cell->mesh.valid();
        cell->level = cell->nextLevel;
    }

    PlacedMeshes& FarWorld::getMeshes()
    {
        return m_meshes;
    }

    FarStats FarWorld::getStats() const
    {
        FarStats stats;
        stats.loadingCount = m_loading.size();

        for(const auto& [place, cell] : m_cells)
        {
            stats.loadedCount += cell->placed.valid();
            stats.shownCount += cell->placed.valid() && cell->use == FarUse::Shown;
            stats.bytes += cell->bytes;
        }

        return stats;
    }

    FarWorld::Cell* FarWorld::find(const CellPlace& place) const
    {
        const auto found = m_cells.find(place);
        return found != m_cells.end() ? found->second.get() : nullptr;
    }

    float FarWorld::getDistance(const CellPlace& place, const Cell& cell) const
    {
        if(!cell.hasBounds)
            return place.getDistance(m_view->position);

        const math::Vec3& viewer = m_view->position;
        return math::length(math::max(math::max(cell.bounds.min - viewer, viewer - cell.bounds.max), math::Vec3(0.0f)));
    }

    uint32_t FarWorld::chooseLevel(float distance) const
    {
        return FarLevels::choose(m_view->error + m_view->errorPerMetre * distance);
    }

    bool FarWorld::hasRoom() const
    {
        constexpr int64_t k_reserve = 64 * 1024 * 1024;
        return m_resources.getFreeMemory() >= k_reserve;
    }

    std::optional<FarWorld::Wanted> FarWorld::findWanted(const CellPlace& place, const Cell& cell) const
    {
        constexpr uint32_t k_farTooFine = 2;

        if(cell.use == FarUse::Unused || cell.isLoading || (cell.isEmpty && !cell.isOutdated))
            return std::nullopt;

        Wanted wanted{.place = place, .distance = getDistance(place, cell)};

        if(wanted.distance > m_view->farthest + k_loadAhead)
            return std::nullopt;

        wanted.level = chooseLevel(wanted.distance);

        if(!cell.level || cell.isOutdated)
            return wanted;

        wanted.isOnlyFiner = wanted.level < *cell.level;
        return wanted.isOnlyFiner || wanted.level >= *cell.level + k_farTooFine ? std::optional(wanted) : std::nullopt;
    }

    void FarWorld::takeArrived()
    {
        std::erase_if(m_loading, [this](const CellPlace& place)
        {
            Cell& cell = *find(place);

            if(!cell.request.isReady())
                return false;

            cell.version = cell.request.take();

            if(!cell.version && m_cache)
                cell.version = m_cache->load(place);
            else if(!cell.version)
                VLX_WARN("The far version of the area {} is damaged, nothing is shown there from far away", place.getName());

            if(cell.version && !cell.version->isEmpty())
                return false;

            removeMesh(cell);
            cell.hasNothing = cell.version.has_value();
            cell.version.reset();
            cell.isEmpty = true;
            cell.isLoading = false;
            return true;
        });
    }

    void FarWorld::freeDistant()
    {
        for(const auto& [place, cell] : m_cells)
        {
            if(cell->placed.valid() && getDistance(place, *cell) > m_view->farthest + k_keepBehind)
                removeMesh(*cell);
        }
    }

    void FarWorld::startLoading()
    {
        constexpr size_t k_maxLoading = 8;

        if(m_loading.size() >= k_maxLoading)
            return;

        std::vector<Wanted> wanted;

        for(const auto& [place, cell] : m_cells)
        {
            if(const std::optional<Wanted> next = findWanted(place, *cell))
                wanted.push_back(*next);
        }

        if(wanted.empty())
            return;

        const bool getsFiner = hasRoom();
        std::ranges::sort(wanted, [](const Wanted& a, const Wanted& b) { return std::tie(a.isOnlyFiner, a.distance) < std::tie(b.isOnlyFiner, b.distance); });

        for(Wanted& next : wanted)
        {
            if(m_loading.size() >= k_maxLoading)
                return;

            if(!getsFiner && next.isOnlyFiner)
                return;

            if(!getsFiner)
                next.level = FarLevels::k_count - 1;

            startLoading(next);
        }
    }

    void FarWorld::startLoading(const Wanted& wanted)
    {
        Cell& cell = *find(wanted.place);
        cell.isLoading = true;
        cell.isOutdated = false;
        cell.nextLevel = wanted.level;

        cell.request = m_streamer.load<FarVersion>(cell.file, {wanted.distance, StreamRank::Objects}, [level = wanted.level](std::span<const std::byte> bytes)
        {
            std::optional<FarVersion> version = FarCache::read(bytes);

            if(version)
                FarLevels::removeFiner(version->mesh, level);

            return version;
        });

        m_loading.push_back(wanted.place);
    }

    void FarWorld::stopLoading()
    {
        for(const CellPlace& place : m_loading)
        {
            Cell& cell = *find(place);
            cell.request = {};
            cell.version.reset();
            cell.isLoading = false;
        }

        m_loading.clear();
        ++m_round;
    }

    void FarWorld::removeMesh(Cell& cell)
    {
        if(cell.mesh.valid())
            m_assets.remove(cell.mesh);

        m_meshes.remove(cell.placed);
        cell.mesh = {};
        cell.placed = {};
        cell.level.reset();
        cell.bytes = 0;
    }
} //namespace vlx::engine
