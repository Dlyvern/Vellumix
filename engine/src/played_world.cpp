#include "engine/played_world.hpp"

#include "cell_content.hpp"
#include "far/hidden_objects.hpp"
#include "scene_objects.hpp"

#include "engine/components/missing_mesh.hpp"
#include "engine/components/saved_object.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/far_world.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace vlx::engine
{
    static constexpr std::chrono::microseconds k_addTime{1000};
    static constexpr std::chrono::microseconds k_waitingAddTime{8000};
    static constexpr std::chrono::microseconds k_removeTime{500};
    static constexpr float k_keepFactor = 1.25f;
    static constexpr float k_nearFactor = 0.25f;

    struct PlayedWorld::Part
    {
        size_t first{0};
        size_t count{0};
        bool isGroup{false};
        Entity entity;
    };

    struct PlayedWorld::Cell
    {
        bool hasFile() const
        {
            return !file.path.empty();
        }

        bool isComplete() const
        {
            return isDamaged || (state == CellState::Loaded && incomplete.empty());
        }

        std::span<const CellObject> getObjects() const
        {
            return content ? content->objects : objects;
        }

        bool hasObjects() const
        {
            return state == CellState::Loaded || (state == CellState::Unloaded && hasLeftovers);
        }

        CellPlace place;
        FilePlace file;
        std::vector<CellObject> objects;
        std::optional<math::AABB> bounds;

        CellState state{CellState::Unloaded};
        float distance{0.0f};
        bool isDamaged{false};
        bool hasLeftovers{false};

        StreamRequest<std::unique_ptr<CellContent>> request;
        std::unique_ptr<CellContent> content;
        std::vector<Part> parts;
        size_t objectCount{0};
        size_t nextPart{0};
        std::vector<Entity> incomplete;

        FarWorld* farWorld{nullptr};
        std::optional<FarUse> farUse;
        bool isHidden{false};
        bool isPresent{false};
    };

    PlayedWorld::PlayedWorld(FileStreamer& streamer, PlayedModels models) : m_streamer(streamer), m_models(std::move(models))
    {

    }

    PlayedWorld::~PlayedWorld() = default;

    void PlayedWorld::setDistanceShare(float share)
    {
        m_distanceShare = std::clamp(share, 0.0f, 1.0f);
    }

    void PlayedWorld::setWhenMissing(WhenMissing whenMissing)
    {
        m_whenMissing = whenMissing;
    }

    void PlayedWorld::start(Scene& scene, std::vector<PlayedCell> cells, const math::Vec3& viewer)
    {
        stop();
        m_scene = &scene;
        m_viewer = viewer;
        HiddenObjects::show(scene);

        scene.each<components::SavedObject>([this](Entity entity, components::SavedObject& saved)
        {
            saved.cell.reset();

            if(!entity.get<components::StaticMesh>() && !entity.get<components::MissingMesh>())
                m_groups.emplace(saved.id, entity);
        });

        std::vector<Entity> farObjects;

        for(PlayedCell& played : cells)
        {
            Cell& cell = *m_cells.emplace_back(std::make_unique<Cell>());
            cell.place = played.place;
            cell.file = std::move(played.file);
            cell.objects = std::move(played.objects);
            cell.bounds = played.bounds;
            cell.distance = cell.place.getDistance(viewer);

            if(cell.hasFile())
                continue;

            const bool isNear = cell.distance <= getLoadDistance();
            cell.parts = findParts(cell.objects);
            cell.state = isNear ? CellState::Loaded : CellState::Unloaded;

            for(Part& part : cell.parts)
            {
                const Entity entity(&scene, cell.objects[part.first].source.getId());

                if(isNear)
                    part.entity = entity;
                else
                    farObjects.push_back(entity);
            }

            for(size_t i = 0; isNear && i < cell.objects.size(); ++i)
            {
                Entity entity(&scene, cell.objects[i].source.getId());
                entity.get<components::SavedObject>()->cell = cell.place;

                if(m_models.isLoadingFor(entity))
                    cell.incomplete.push_back(entity);
            }
        }

        scene.destroy(farObjects);
        startFarWorld();
        chooseCells();
        m_hasNewCells = true;
        updatePresentCells();
        updateFarWorld();
    }

    void PlayedWorld::stop()
    {
        ++m_revision;
        m_scene = nullptr;
        m_busy.clear();
        m_cells.clear();
        m_groups.clear();
        m_checkedCell = 0;
        m_checkedPart = 0;
    }

    void PlayedWorld::update(const math::Vec3& viewer)
    {
        if(!m_scene)
            return;

        m_viewer = viewer;
        chooseCells();
        startReading();
        addObjects(Clock::now() + (isWaiting(viewer) ? k_waitingAddTime : k_addTime));
        removeObjects(Clock::now() + k_removeTime);
        std::erase_if(m_busy, [](const Cell* cell) { return cell->state == CellState::Loaded || cell->state == CellState::Unloaded; });

        removeLost();
        finishObjects();
        updatePresentCells();
        updateFarWorld();
    }

    bool PlayedWorld::isReady(const math::Vec3& viewer) const
    {
        const float nearDistance = getNearDistance();
        return std::ranges::all_of(m_cells, [&](const std::unique_ptr<Cell>& cell) { return cell->isComplete() || cell->place.getDistance(viewer) > nearDistance; });
    }

    bool PlayedWorld::isWaiting(const math::Vec3& viewer) const
    {
        return m_whenMissing == WhenMissing::Wait && !isReady(viewer);
    }

    bool PlayedWorld::isBusy() const
    {
        return !m_busy.empty();
    }

    float PlayedWorld::getLoadDistance() const
    {
        if(!m_scene)
            return 0.0f;

        const WorldSettings& settings = m_scene->getWorldSettings();
        return settings.loadEverything ? std::numeric_limits<float>::infinity() : settings.loadDistance * m_distanceShare;
    }

    std::map<CellPlace, CellState> PlayedWorld::getCells() const
    {
        std::map<CellPlace, CellState> cells;

        for(const std::unique_ptr<Cell>& cell : m_cells)
        {
            const auto [known, isNew] = cells.emplace(cell->place, cell->state);

            if(!isNew && known->second == CellState::Unloaded)
                known->second = cell->state;
        }

        return cells;
    }

    uint64_t PlayedWorld::getRevision() const
    {
        return m_revision;
    }

    std::vector<PlayedWorld::Part> PlayedWorld::findParts(std::span<const CellObject> objects)
    {
        std::vector<Part> parts;

        for(size_t i = 0; i < objects.size(); ++i)
        {
            if(objects[i].isTop)
                parts.push_back({i, 0, objects[i].isGroup, {}});

            ++parts.back().count;
        }

        return parts;
    }

    float PlayedWorld::getNearDistance() const
    {
        return getLoadDistance() * k_nearFactor;
    }

    bool PlayedWorld::isFar(const math::Vec3& position) const
    {
        const std::optional<CellPlace> place = CellPlace::find(position);
        return !place || place->getDistance(m_viewer) > getLoadDistance() * k_keepFactor;
    }

    void PlayedWorld::chooseCells()
    {
        const float loadDistance = getLoadDistance();
        const float keepDistance = loadDistance * k_keepFactor;
        m_busy.clear();

        for(const std::unique_ptr<Cell>& owned : m_cells)
        {
            Cell& cell = *owned;
            cell.distance = cell.place.getDistance(m_viewer);

            const bool isWanted = cell.distance <= loadDistance && !cell.isDamaged;
            const bool isKept = cell.distance <= keepDistance;

            if(isWanted && (cell.state == CellState::Unloaded || cell.state == CellState::Unloading))
            {
                cell.nextPart = 0;
                setState(cell, CellState::Loading);
            }
            else if(!isKept && canUnload(cell))
            {
                cell.request = {};
                cell.content.reset();
                cell.incomplete.clear();
                cell.nextPart = cell.parts.size();
                setState(cell, CellState::Unloading);
            }

            if(cell.state == CellState::Loading || cell.state == CellState::Unloading)
                m_busy.push_back(&cell);
        }

        std::ranges::stable_sort(m_busy, {}, &Cell::distance);
    }

    void PlayedWorld::setState(Cell& cell, CellState state)
    {
        cell.state = state;
        ++m_revision;
    }

    void PlayedWorld::startReading()
    {
        constexpr size_t k_maxCells = 16;
        size_t count = 0;

        for(Cell* cell : m_busy)
        {
            if(cell->state != CellState::Loading || !cell->hasFile())
                continue;

            if(++count > k_maxCells)
                return;

            if(cell->request.isActive())
                cell->request.setDistance(cell->distance);
            else if(!cell->content)
                cell->request = m_streamer.load<std::unique_ptr<CellContent>>(cell->file, {cell->distance, StreamRank::Objects}, [name = cell->place.getName()](std::span<const std::byte> bytes) { return std::optional(CellContent::read(bytes, name)); });
        }
    }

    void PlayedWorld::addObjects(Clock::time_point end)
    {
        for(Cell* cell : m_busy)
        {
            if(cell->state == CellState::Loading && takeContent(*cell) && !continueLoading(*cell, end))
                return;
        }
    }

    bool PlayedWorld::takeContent(Cell& cell)
    {
        if(!cell.hasFile())
            return true;

        if(cell.content)
            return true;

        if(!cell.request.isReady())
            return false;

        cell.content = cell.request.take().value_or(nullptr);

        if(!cell.content)
        {
            VLX_ERROR("The area {} could not be loaded, its objects are missing", cell.place.getName());
            cell.isDamaged = true;
            setState(cell, CellState::Unloaded);
            return false;
        }

        if(const size_t count = cell.content->objects.size(); cell.parts.empty() || cell.objectCount != count)
        {
            for(Part& part : cell.parts)
                part.entity.destroy();

            cell.parts = findParts(cell.content->objects);
            cell.objectCount = count;
        }

        return true;
    }

    bool PlayedWorld::continueLoading(Cell& cell, Clock::time_point end)
    {
        std::vector<Entity> added;

        if(cell.nextPart == 0)
            setHidden(cell, cell.farWorld && cell.farWorld->isShown(cell.place));

        while(cell.nextPart < cell.parts.size() && Clock::now() < end)
        {
            Part& part = cell.parts[cell.nextPart++];

            if(!part.entity.isValid())
                part.entity = addPart(cell, part, added);
        }

        m_models.loadFor(added);

        for(const Entity entity : added)
        {
            if(cell.isHidden)
                HiddenObjects::hide(entity, cell.place);

            if(m_models.isLoadingFor(entity))
                cell.incomplete.push_back(entity);
        }

        if(cell.nextPart < cell.parts.size())
            return false;

        cell.content.reset();
        setState(cell, CellState::Loaded);
        return true;
    }

    Entity PlayedWorld::addPart(const Cell& cell, const Part& part, std::vector<Entity>& added)
    {
        const std::span<const CellObject> objects = cell.getObjects();
        const CellObject& top = objects[part.first];
        Entity source = top.source;
        const components::SavedObject saved = *source.get<components::SavedObject>();
        Entity parent;

        if(const auto group = top.group ? m_groups.find(*top.group) : m_groups.end(); group != m_groups.end())
        {
            if(!group->second.isValid())
                return {};

            parent = group->second;
        }

        const size_t firstAdded = added.size();
        const size_t siblingIndex = findSiblingIndex(*m_scene, parent, saved.order);

        for(const CellObject& object : objects.subspan(part.first, part.count))
        {
            Entity entity = m_scene->createEntity();

            if(object.parent)
                entity.setParent(added[firstAdded + *object.parent - part.first]);
            else
                entity.setParent(parent, siblingIndex);

            entity.copyFrom(object.source);
            entity.remove<components::HiddenUntilComplete>();
            entity.get<components::SavedObject>()->cell = cell.place;

            if(object.primitive != Primitive::None)
                entity.get<components::StaticMesh>()->mesh = m_models.loadPrimitive(object.primitive);

            added.push_back(entity);
        }

        const Entity entity = added[firstAdded];

        if(part.isGroup)
            m_groups.insert_or_assign(saved.id, entity);

        return entity;
    }

    void PlayedWorld::removeObjects(Clock::time_point end)
    {
        for(auto cell = m_busy.rbegin(); cell != m_busy.rend(); ++cell)
        {
            if((*cell)->state == CellState::Unloading && !continueUnloading(**cell, end))
                return;
        }
    }

    bool PlayedWorld::continueUnloading(Cell& cell, Clock::time_point end)
    {
        constexpr size_t k_partsPerCheck = 16;
        std::vector<Entity> leaving;

        while(cell.nextPart > 0)
        {
            if(Clock::now() >= end)
                return false;

            for(size_t i = 0; i < k_partsPerCheck && cell.nextPart > 0; ++i)
            {
                Part& part = cell.parts[--cell.nextPart];

                if(part.isGroup)
                    m_scene->destroy(std::exchange(leaving, {}));

                if(canLeave(cell, part))
                    leaving.push_back(std::exchange(part.entity, {}));
            }

            m_scene->destroy(std::exchange(leaving, {}));
        }

        setHidden(cell, false);
        cell.hasLeftovers = std::ranges::any_of(cell.parts, [](const Part& part) { return part.entity.isValid(); });
        setState(cell, CellState::Unloaded);
        return true;
    }

    void PlayedWorld::removeLost()
    {
        constexpr size_t k_partsPerFrame = 128;
        std::vector<Entity> lost;
        size_t left = k_partsPerFrame;

        for(size_t visited = 0; visited < m_cells.size() && left > 0; ++visited)
        {
            Cell& cell = *m_cells[m_checkedCell];
            const bool isChecked = cell.hasObjects() && !isWaitingToLeave(cell);

            for(; isChecked && m_checkedPart < cell.parts.size() && left > 0; --left)
            {
                if(Part& part = cell.parts[m_checkedPart++]; canLeave(cell, part))
                    lost.push_back(std::exchange(part.entity, {}));
            }

            if(isChecked && m_checkedPart < cell.parts.size())
                break;

            m_checkedCell = (m_checkedCell + 1) % m_cells.size();
            m_checkedPart = 0;
        }

        m_scene->destroy(lost);
    }

    bool PlayedWorld::canLeave(const Cell& cell, const Part& part) const
    {
        if(!part.entity.isValid())
            return false;

        if(part.isGroup)
            return cell.state != CellState::Loaded && part.entity.getChildCount() == 0;

        return isFar(part.entity.getWorldPosition());
    }

    void PlayedWorld::finishObjects()
    {
        constexpr size_t k_farObjectsPerFrame = 256;
        const float nearDistance = getNearDistance();
        size_t farCount = 0;

        for(const std::unique_ptr<Cell>& cell : m_cells)
        {
            const bool isUrgent = cell->isHidden || cell->distance <= nearDistance;

            while(!cell->incomplete.empty() && (isUrgent || farCount < k_farObjectsPerFrame))
            {
                const Entity entity = cell->incomplete.back();

                if(m_models.isLoadingFor(entity))
                    break;

                m_models.loadFor({&entity, 1});
                cell->incomplete.pop_back();
                farCount += isUrgent ? 0 : 1;
            }

            if(cell->isHidden && cell->isComplete())
                setHidden(*cell, false);
        }
    }

    void PlayedWorld::updatePresentCells()
    {
        for(const std::unique_ptr<Cell>& cell : m_cells)
        {
            const bool isPresent = cell->state == CellState::Loaded && !cell->isHidden && cell->incomplete.empty();
            m_hasNewCells |= std::exchange(cell->isPresent, isPresent) != isPresent;
        }

        if(!std::exchange(m_hasNewCells, false))
            return;

        PresentCells::Cells cells;

        for(const std::unique_ptr<Cell>& cell : m_cells)
        {
            const auto [known, isNew] = cells.try_emplace(cell->place, PresentCell{cell->bounds, cell->isPresent});

            if(isNew)
                continue;

            known->second.isComplete &= cell->isPresent;

            if(known->second.bounds && cell->bounds)
                known->second.bounds = math::merge(*known->second.bounds, *cell->bounds);
            else
                known->second.bounds.reset();
        }

        m_scene->presentCells().set(std::move(cells));
    }

    void PlayedWorld::startFarWorld()
    {
        if(!m_models.farWorld)
            return;

        m_models.farWorld->useNone();
        std::map<CellPlace, Cell*> cells;

        for(const std::unique_ptr<Cell>& cell : m_cells)
        {
            Cell*& used = cells[cell->place];

            if(!used || cell->hasFile())
                used = cell.get();
        }

        for(const auto& [place, cell] : cells)
            cell->farWorld = m_models.farWorld;
    }

    void PlayedWorld::updateFarWorld()
    {
        for(const std::unique_ptr<Cell>& cell : m_cells)
        {
            const FarUse use = findFarUse(*cell);

            if(cell->farWorld && std::exchange(cell->farUse, use) != use)
                cell->farWorld->use(cell->place, use);
        }
    }

    FarUse PlayedWorld::findFarUse(const Cell& cell) const
    {
        const bool isStarting = cell.state == CellState::Loading && cell.nextPart == 0;
        const bool hasRealObjects = cell.state == CellState::Loaded || cell.state == CellState::Loading;

        if(!hasRealObjects || cell.isHidden || (isStarting && cell.farWorld && cell.farWorld->isShown(cell.place)))
            return FarUse::Shown;

        return cell.distance > getLoadDistance() ? FarUse::Prepared : FarUse::Unused;
    }

    bool PlayedWorld::canUnload(const Cell& cell) const
    {
        if(cell.state != CellState::Loaded && cell.state != CellState::Loading)
            return false;

        return !cell.farWorld || cell.isHidden || cell.farWorld->isReady(cell.place);
    }

    bool PlayedWorld::isWaitingToLeave(const Cell& cell) const
    {
        return cell.state == CellState::Loaded && cell.distance > getLoadDistance() * k_keepFactor;
    }

    void PlayedWorld::setHidden(Cell& cell, bool isHidden)
    {
        if(std::exchange(cell.isHidden, isHidden) && !isHidden)
            HiddenObjects::show(*m_scene, cell.place);
    }
} //namespace vlx::engine
