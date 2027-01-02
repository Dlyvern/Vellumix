#include "engine/world_cells.hpp"

#include "far/hidden_objects.hpp"
#include "object_json.hpp"
#include "scene_cells.hpp"
#include "scene_folder.hpp"
#include "scene_objects.hpp"
#include "scene_writer.hpp"

#include "engine/components/missing_mesh.hpp"
#include "engine/components/saved_object.hpp"
#include "engine/far_world.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <exception>
#include <format>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace vlx::engine
{
    static constexpr std::chrono::milliseconds k_workTime{2};

    struct WorldCells::Content
    {
        nlohmann::json json;
        ArrangedScene arranged;
    };

    struct WorldCells::Cell
    {
        CellInfo info;
        CellState state{CellState::Unloaded};
        std::vector<Entity> entities;

        StreamRequest<std::unique_ptr<Content>> request;
        std::unique_ptr<Content> content;
        size_t nextObject{0};
        bool leavesNext{false};

        bool isHidden{false};
        std::vector<Entity> incomplete;
        bool isPresent{false};

        bool isComplete() const
        {
            return state == CellState::Loaded && !isHidden && incomplete.empty();
        }
    };

    WorldCells::WorldCells(FileStreamer& streamer, const AssetStore& assets, const assets::AssetDatabase& database, SceneMeshes meshes) : m_streamer(streamer), m_meshes(std::move(meshes)), m_writer(std::make_unique<SceneWriter>(assets, database))
    {

    }

    WorldCells::~WorldCells() = default;

    void WorldCells::setScene(Scene* scene)
    {
        m_scene = scene;
        startNew();
    }

    void WorldCells::startNew()
    {
        ++m_revision;
        m_folder.clear();
        m_busy.clear();
        m_cells.clear();
        m_hasNewCells = true;
        m_refused.clear();
        m_damaged.clear();
        m_saved.clear();
        m_groups.clear();
        m_savedCamera.reset();

        if(m_scene)
            remember(m_writer->write(*m_scene, findLastOrder()));
    }

    bool WorldCells::open(const std::filesystem::path& path, const ChooseCells& choose)
    {
        const Clock::time_point start = Clock::now();
        const PrimitiveLoader noPrimitives = [](Primitive) { return MeshId{}; };

        try
        {
            const SceneFolder folder(path);
            folder.finishSaving();

            const SceneFolder::Main main = folder.readMain();
            WorldStart world;
            std::set<CellPlace> chosen;

            for(const auto& [place, info] : main.cells)
            {
                world.cells.push_back({place, CellState::Unloaded, &info});

                if(!info.groups || !choose)
                    chosen.insert(place);
            }

            if(choose)
            {
                Scene check("Check");
                addObjects(SceneCells::arrange(main.json), check, noPrimitives);

                if(const Entity camera = check.getActiveCamera(); camera.isValid())
                    world.camera = camera.getWorldMatrix();

                for(const CellPlace& place : choose(world))
                {
                    if(main.cells.contains(place))
                        chosen.insert(place);
                }
            }

            const std::vector<CellPlace> places(chosen.begin(), chosen.end());
            const std::vector<nlohmann::json> cells = folder.readCells(main, places);

            std::vector<const nlohmann::json*> parts{&main.json};
            std::ranges::transform(cells, std::back_inserter(parts), [](const nlohmann::json& cell) { return &cell; });

            if(!main.unknown.is_null())
                parts.push_back(&main.unknown);

            const ArrangedScene arranged = SceneCells::arrangeParts(parts);

            Scene check("Check");
            addObjects(arranged, check, noPrimitives);

            m_meshes.cancelLoading();
            m_scene->clear();
            m_busy.clear();
            m_cells.clear();
            m_hasNewCells = true;
            m_refused.clear();
            m_damaged.clear();
            ++m_revision;
            m_folder = main.folder;

            for(const auto& [place, info] : main.cells)
            {
                auto cell = std::make_unique<Cell>();
                cell->info = info;
                cell->state = chosen.contains(place) ? CellState::Loaded : CellState::Unloaded;
                m_cells.emplace(place, std::move(cell));
            }

            findMissingInfo(arranged, places);
            const std::vector<Entity> entities = addObjects(arranged, *m_scene, m_meshes.loadPrimitive);
            remember(m_writer->write(*m_scene, findLastOrder()));

            for(size_t i = 0; i < entities.size(); ++i)
            {
                const size_t part = arranged.objects[i].part;

                if(part == 0 || part > places.size())
                    continue;

                const CellPlace& place = places[part - 1];
                Entity entity = entities[i];
                Cell& cell = *m_cells.at(place);
                auto& saved = *entity.get<components::SavedObject>();

                saved.cell = place;
                m_saved.at(saved.id).place = place;
                cell.entities.push_back(entity);

                if(entity.get<components::MissingMesh>())
                    cell.incomplete.push_back(entity);
            }

            loadMeshes(entities);

            if(const size_t orphans = arranged.countOrphans(); orphans > 0)
                VLX_WARN("The parents of {} objects are missing, they are at the top of the scene now", orphans);

            VLX_INFO("Loaded {} entities from {} in {:.1f} ms, {} of {} cells", entities.size(), core::toUtf8(path), std::chrono::duration<double, std::milli>(Clock::now() - start).count(), places.size(), m_cells.size());
            return true;
        }
        catch(const std::exception& error)
        {
            VLX_ERROR("Failed to read scene {}: {}", core::toUtf8(path), error.what());
            return false;
        }
    }

    bool WorldCells::save(const std::filesystem::path& path)
    {
        const Clock::time_point start = Clock::now();

        try
        {
            finish();

            WrittenScene written = m_writer->write(*m_scene, findLastOrder());
            SceneCells::Places places = SceneCells::findPlaces(written.objects, findKeptGroups());

            for(std::vector<CellPlace> touched = findTouched(written, places.cells, places.isSplit); !touched.empty(); touched = findTouched(written, places.cells, places.isSplit))
            {
                load(touched);
                finish();

                if(!m_damaged.empty())
                    throw std::runtime_error("objects were moved into an area that can not be loaded");

                VLX_INFO("Loaded {} cells before saving, because objects or groups of them were moved", touched.size());
                written = m_writer->write(*m_scene, findLastOrder());
                places = SceneCells::findPlaces(written.objects, findKeptGroups());
            }

            SceneFolder::KeptCells kept{m_folder, {}};

            for(const auto& [place, cell] : m_cells)
            {
                if(cell->state == CellState::Unloaded)
                    kept.cells.emplace(place, cell->info);
            }

            const size_t lostMeshes = written.countLostMeshes();
            const SceneFolder folder(path);
            const SceneText text = SceneCells::split(written.objects, places, written.activeCamera, m_scene->getWorldSettings());
            const size_t changedCount = folder.write(text, kept);
            const SceneFolder::Main main = folder.readMain();

            ++m_revision;
            m_folder = main.folder;
            HiddenObjects::show(*m_scene);
            m_hasNewCells = true;
            m_cells.clear();
            m_refused.clear();

            for(const auto& [place, info] : main.cells)
            {
                auto cell = std::make_unique<Cell>();
                cell->info = info;
                cell->state = kept.cells.contains(place) ? CellState::Unloaded : CellState::Loaded;
                m_cells.emplace(place, std::move(cell));
            }

            remember(written);

            for(size_t i = 0; i < written.entities.size(); ++i)
            {
                Entity entity = written.entities[i].entity;
                entity.get<components::SavedObject>()->cell = places.cells[i];

                if(!places.cells[i])
                    continue;

                Cell& cell = *m_cells.at(*places.cells[i]);
                cell.entities.push_back(entity);
                m_saved.at(written.objects[i].saved.id).place = places.cells[i];

                if(entity.get<components::MissingMesh>() && m_meshes.isLoadingFor(entity))
                    cell.incomplete.push_back(entity);
            }

            updatePresentCells(true);

            if(lostMeshes > 0)
                VLX_WARN("{} entities were saved without their mesh, it is neither a primitive nor a project asset", lostMeshes);

            VLX_INFO("Saved {} entities to {} in {:.1f} ms, {} of {} cells changed", written.entities.size(), core::toUtf8(path), std::chrono::duration<double, std::milli>(Clock::now() - start).count(), changedCount, m_cells.size());
            return true;
        }
        catch(const std::exception& error)
        {
            VLX_ERROR("Failed to save scene {}: {}", core::toUtf8(path), error.what());
            return false;
        }
    }

    bool WorldCells::isModified() const
    {
        if(!m_scene)
            return false;

        if(m_scene->getWorldSettings() != m_savedWorld)
            return true;

        const WrittenScene written = m_writer->write(*m_scene, findLastOrder());
        const std::optional<assets::AssetId> camera = written.activeCamera ? std::optional(written.objects[*written.activeCamera].saved.id) : std::nullopt;

        if(written.objects.size() != m_saved.size() || camera != m_savedCamera)
            return true;

        for(size_t i = 0; i < written.objects.size(); ++i)
        {
            const auto saved = m_saved.find(written.objects[i].saved.id);

            if(saved == m_saved.end() || saved->second.hash != written.entities[i].hash)
                return true;
        }

        return false;
    }

    void WorldCells::load(std::span<const CellPlace> places, const math::Vec3& viewer)
    {
        ++m_revision;
        m_refused.clear();
        m_damaged.clear();

        for(const CellPlace& place : places)
        {
            const auto found = m_cells.find(place);

            if(found == m_cells.end())
                continue;

            Cell& cell = *found->second;
            cell.leavesNext = false;

            if(cell.state == CellState::Unloaded)
            {
                startLoading(place, cell, place.getDistance(viewer));
                m_busy.push_back(place);
            }
            else if(cell.state == CellState::Unloading)
            {
                cell.state = CellState::Loaded;
                std::erase(m_busy, place);
            }
        }
    }

    void WorldCells::unload(std::span<const CellPlace> places)
    {
        ++m_revision;
        m_refused.clear();
        m_damaged.clear();

        for(const CellPlace& place : places)
        {
            const auto found = m_cells.find(place);

            if(found == m_cells.end())
                continue;

            Cell& cell = *found->second;

            if(cell.state == CellState::Loaded)
            {
                cell.state = CellState::Unloading;
                m_busy.push_back(place);
            }
            else if(cell.state == CellState::Loading && cell.content)
            {
                cell.leavesNext = true;
            }
            else if(cell.state == CellState::Loading)
            {
                cell.request = {};
                cell.state = CellState::Unloaded;
                std::erase(m_busy, place);
            }
        }
    }

    void WorldCells::update()
    {
        if(isBusy())
            advance(Clock::now() + k_workTime);

        for(const auto& [place, cell] : m_cells)
        {
            if(cell->state == CellState::Loaded)
                finishObjects(place, *cell);
        }

        updatePresentCells();
        updateFarWorld();
    }

    void WorldCells::finish()
    {
        while(isBusy())
        {
            advance(Clock::time_point::max());

            if(isBusy())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    bool WorldCells::isBusy() const
    {
        return !m_busy.empty();
    }

    bool WorldCells::isComplete() const
    {
        return std::ranges::all_of(m_cells, [](const auto& entry) { return entry.second->state == CellState::Loaded; });
    }

    std::vector<CellStatus> WorldCells::getCells() const
    {
        std::vector<CellStatus> cells;
        cells.reserve(m_cells.size());

        for(const auto& [place, cell] : m_cells)
            cells.push_back({place, cell->state, &cell->info});

        return cells;
    }

    CellState WorldCells::getState(const CellPlace& place) const
    {
        const auto found = m_cells.find(place);
        return found != m_cells.end() ? found->second->state : CellState::Unloaded;
    }

    std::vector<PlayedCell> WorldCells::findPlayedCells() const
    {
        const WrittenScene written = m_writer->write(*m_scene, findLastOrder());
        const SceneCells::Places places = SceneCells::findPlaces(written.objects, findKeptGroups());

        std::map<CellPlace, std::vector<CellObject>> loaded;
        std::vector<size_t> numbers(written.objects.size());

        for(size_t i = 0; i < written.objects.size(); ++i)
        {
            if(!places.cells[i])
                continue;

            const std::optional<size_t>& parent = written.objects[i].parent;
            std::vector<CellObject>& objects = loaded[*places.cells[i]];
            numbers[i] = objects.size();

            CellObject& object = objects.emplace_back();
            object.source = written.entities[i].entity;
            object.isTop = !parent || places.isSplit[*parent];
            object.isGroup = places.isSplit[i];

            if(!object.isTop)
                object.parent = numbers[*parent];
            else if(parent)
                object.group = written.objects[*parent].saved.id;
        }

        std::vector<PlayedCell> cells;
        cells.reserve(loaded.size() + m_cells.size());

        for(auto& [place, objects] : loaded)
        {
            const auto known = m_cells.find(place);
            cells.push_back({place, {}, std::move(objects), known != m_cells.end() ? std::optional(known->second->info.bounds) : std::nullopt});
        }

        for(const auto& [place, cell] : m_cells)
        {
            if(cell->state != CellState::Loaded)
                cells.push_back({place, {m_folder / SceneFolder::getFileName(place)}, {}, cell->info.bounds});
        }

        return cells;
    }

    uint64_t WorldCells::getRevision() const
    {
        return m_revision;
    }

    bool WorldCells::takeUnloaded()
    {
        return std::exchange(m_unloaded, false);
    }

    const std::vector<CellPlace>& WorldCells::getRefused() const
    {
        return m_refused;
    }

    const std::vector<CellPlace>& WorldCells::getDamaged() const
    {
        return m_damaged;
    }

    std::unique_ptr<WorldCells::Content> WorldCells::readContent(std::span<const std::byte> bytes, const std::string& name)
    {
        try
        {
            auto content = std::make_unique<Content>();
            content->json = SceneFolder::parseCell({reinterpret_cast<const char*>(bytes.data()), bytes.size()}, name);
            content->arranged = SceneCells::arrange(content->json);

            Scene check("Check");
            addObjects(content->arranged, check, [](Primitive) { return MeshId{}; });
            return content;
        }
        catch(const std::exception& error)
        {
            VLX_ERROR("Failed to read {}: {}", name, error.what());
            return nullptr;
        }
    }

    void WorldCells::findMissingInfo(const ArrangedScene& arranged, std::span<const CellPlace> places)
    {
        std::set<CellPlace> incomplete;

        for(const CellPlace& place : places)
        {
            CellInfo& info = m_cells.at(place)->info;

            if(info.groups)
                continue;

            info.groups.emplace();
            incomplete.insert(place);
        }

        for(const ArrangedObject& object : arranged.objects)
        {
            if(object.part == 0 || object.part > places.size() || !incomplete.contains(places[object.part - 1]))
                continue;

            CellInfo& info = m_cells.at(places[object.part - 1])->info;
            std::vector<assets::AssetId>& groups = *info.groups;
            const bool isInside = object.parent && arranged.objects[*object.parent].part == object.part;

            if(isInside)
                continue;

            info.lastOrder = std::max(info.lastOrder, object.saved->order);

            if(object.parent && std::ranges::find(groups, *object.parentId) == groups.end())
                groups.push_back(*object.parentId);
        }
    }

    void WorldCells::startLoading(const CellPlace& place, Cell& cell, float distance)
    {
        const std::string name = SceneFolder::getFileName(place);
        const StreamUnpack<std::unique_ptr<Content>> unpack = [name](std::span<const std::byte> bytes) { return std::optional(readContent(bytes, name)); };

        cell.state = CellState::Loading;
        cell.nextObject = 0;
        cell.request = m_streamer.load<std::unique_ptr<Content>>({m_folder / name}, {distance, StreamRank::Objects}, unpack);
    }

    void WorldCells::advance(Clock::time_point end)
    {
        const size_t finishedCount = std::erase_if(m_busy, [&](const CellPlace& place)
        {
            Cell& cell = *m_cells.at(place);

            if(cell.state == CellState::Loading && !continueLoading(place, cell, end))
                return false;

            if(cell.state != CellState::Unloading)
                return true;

            if(Clock::now() >= end || !canUnload(place, end))
                return false;

            if(isChanged(place, cell))
            {
                cell.state = CellState::Loaded;
                m_refused.push_back(place);
                return true;
            }

            removeObjects(cell);
            cell.state = CellState::Unloaded;
            m_unloaded = true;
            return true;
        });

        m_revision += finishedCount;

        if(!m_added.empty())
            loadMeshes(std::exchange(m_added, {}));
    }

    bool WorldCells::continueLoading(const CellPlace& place, Cell& cell, Clock::time_point end)
    {
        constexpr size_t k_objectsPerCheck = 16;

        if(!cell.content)
        {
            if(!cell.request.isReady())
                return false;

            cell.content = cell.request.take().value_or(nullptr);

            if(!cell.content)
            {
                VLX_ERROR("The area {} could not be loaded, it stays unloaded", place.getName());
                cell.state = CellState::Unloaded;
                m_damaged.push_back(place);
                return true;
            }
        }

        const std::vector<ArrangedObject>& objects = cell.content->arranged.objects;

        for(size_t count = 0; cell.nextObject < objects.size(); ++count)
        {
            if(count % k_objectsPerCheck == 0 && Clock::now() >= end)
                return false;

            if(cell.nextObject == 0)
                cell.isHidden = m_meshes.farWorld && m_meshes.farWorld->isShown(place);

            addObject(place, cell, objects[cell.nextObject++]);
        }

        cell.content.reset();
        cell.state = std::exchange(cell.leavesNext, false) ? CellState::Unloading : CellState::Loaded;
        return true;
    }

    void WorldCells::addObject(const CellPlace& place, Cell& cell, const ArrangedObject& object)
    {
        components::SavedObject saved = *object.saved;
        saved.cell = place;

        if(m_saved.contains(saved.id))
            return;

        Entity parent;

        if(object.parentId)
        {
            const auto found = m_saved.find(*object.parentId);
            const bool isKnown = found != m_saved.end();

            if(isKnown && !found->second.entity.isValid())
            {
                m_saved.emplace(saved.id, Saved{{}, 0, place});
                cell.entities.emplace_back();
                return;
            }

            if(isKnown)
                parent = found->second.entity;
            else
                VLX_WARN("The parent of an object in {} is missing, it is at the top of the scene now", place.getName());
        }

        const size_t index = object.parent ? std::numeric_limits<size_t>::max() : findSiblingIndex(*m_scene, parent, saved.order);
        Entity entity = m_scene->createEntity();
        entity.setParent(parent, index);
        entity.add<components::SavedObject>(saved);
        readObject(*object.json, entity, m_meshes.loadPrimitive);

        m_saved.emplace(saved.id, Saved{entity, m_writer->findHash(entity), place});
        cell.entities.push_back(entity);
        m_added.push_back(entity);

        if(cell.isHidden)
            HiddenObjects::hide(entity, place);

        if(entity.get<components::MissingMesh>())
            cell.incomplete.push_back(entity);
    }

    void WorldCells::loadMeshes(std::span<const Entity> entities) const
    {
        std::vector<assets::AssetId> ids;
        std::unordered_set<assets::AssetId> known;

        for(Entity entity : entities)
        {
            const auto* missing = entity.get<components::MissingMesh>();

            if(missing && known.insert(missing->asset).second)
                ids.push_back(missing->asset);
        }

        m_meshes.loadModels(ids);
    }

    bool WorldCells::isChanged(const CellPlace& place, const Cell& cell) const
    {
        for(Entity entity : cell.entities)
        {
            const auto* saved = entity.get<components::SavedObject>();
            const auto found = saved ? m_saved.find(saved->id) : m_saved.end();

            if(found == m_saved.end() || found->second.entity != entity || found->second.hash != m_writer->findHash(entity))
                return true;

            bool hasOtherChild = false;
            entity.eachChild([&](Entity child) { hasOtherChild = hasOtherChild || !isOwnChild(place, child); });

            if(hasOtherChild)
                return true;
        }

        return false;
    }

    bool WorldCells::isOwnChild(const CellPlace& place, Entity child) const
    {
        const auto* saved = child.get<components::SavedObject>();
        const auto found = saved ? m_saved.find(saved->id) : m_saved.end();
        return found != m_saved.end() && found->second.entity == child && found->second.place == place;
    }

    void WorldCells::removeObjects(Cell& cell)
    {
        while(!cell.entities.empty())
        {
            Entity entity = cell.entities.back();
            cell.entities.pop_back();
            m_saved.erase(entity.get<components::SavedObject>()->id);
            entity.destroy();
        }

        cell.incomplete.clear();
        cell.isHidden = false;
    }

    void WorldCells::updateFarWorld()
    {
        if(!m_meshes.farWorld)
            return;

        for(const auto& [place, cell] : m_cells)
            m_meshes.farWorld->use(place, findFarUse(place, *cell));
    }

    void WorldCells::finishObjects(const CellPlace& place, Cell& cell)
    {
        constexpr size_t k_objectsPerFrame = 256;

        for(size_t count = 0; !cell.incomplete.empty(); ++count)
        {
            const Entity entity = cell.incomplete.back();

            if(m_meshes.isLoadingFor(entity) || (count == k_objectsPerFrame && !cell.isHidden))
                return;

            m_meshes.loadFor({&entity, 1});
            cell.incomplete.pop_back();
        }

        if(std::exchange(cell.isHidden, false))
            HiddenObjects::show(*m_scene, place);
    }

    void WorldCells::updatePresentCells(bool isReassigned)
    {
        for(const auto& [place, cell] : m_cells)
        {
            const bool isComplete = cell->isComplete();
            m_hasNewCells |= std::exchange(cell->isPresent, isComplete) != isComplete;
        }

        if(!m_scene || !std::exchange(m_hasNewCells, false))
            return;

        PresentCells::Cells cells;

        for(const auto& [place, cell] : m_cells)
            cells.emplace_hint(cells.end(), place, PresentCell{cell->info.bounds, cell->isPresent});

        if(isReassigned)
            m_scene->presentCells().reassign(std::move(cells));
        else
            m_scene->presentCells().set(std::move(cells));
    }

    FarUse WorldCells::findFarUse(const CellPlace& place, const Cell& cell) const
    {
        const bool isStarting = cell.state == CellState::Loading && cell.nextObject == 0;

        if(cell.state == CellState::Unloaded || cell.isHidden || (isStarting && m_meshes.farWorld->isShown(place)))
            return FarUse::Shown;

        return cell.state == CellState::Unloading ? FarUse::Prepared : FarUse::Unused;
    }

    bool WorldCells::canUnload(const CellPlace& place, Clock::time_point end) const
    {
        return !m_meshes.farWorld || end == Clock::time_point::max() || m_meshes.farWorld->isReady(place);
    }

    double WorldCells::findLastOrder() const
    {
        double last = std::numeric_limits<double>::lowest();

        for(const auto& [place, cell] : m_cells)
        {
            if(cell->state != CellState::Loaded)
                last = std::max(last, cell->info.lastOrder);
        }

        return last;
    }

    std::unordered_set<assets::AssetId> WorldCells::findKeptGroups() const
    {
        std::unordered_set<assets::AssetId> groups;

        for(const auto& [place, cell] : m_cells)
        {
            if(cell->state != CellState::Loaded && cell->info.groups)
                groups.insert(cell->info.groups->begin(), cell->info.groups->end());
        }

        return groups;
    }

    std::vector<CellPlace> WorldCells::findTouched(const WrittenScene& written, std::span<const std::optional<CellPlace>> places, const std::vector<bool>& isSplit) const
    {
        const auto isUnloaded = [this](const CellPlace& place)
        {
            const auto found = m_cells.find(place);
            return found != m_cells.end() && found->second->state != CellState::Loaded;
        };

        std::set<CellPlace> touched;
        std::unordered_set<assets::AssetId> untouchedGroups;

        for(size_t i = 0; i < written.objects.size(); ++i)
        {
            if(places[i])
            {
                if(isUnloaded(*places[i]))
                    touched.insert(*places[i]);

                continue;
            }

            const auto before = m_groups.find(written.objects[i].saved.id);

            if(before != m_groups.end() && isSplit[i] && before->second == written.entities[i].matrix)
                untouchedGroups.insert(before->first);
        }

        for(const auto& [place, cell] : m_cells)
        {
            if(cell->state == CellState::Loaded || !cell->info.groups)
                continue;

            if(!std::ranges::all_of(*cell->info.groups, [&](assets::AssetId group) { return untouchedGroups.contains(group); }))
                touched.insert(place);
        }

        return {touched.begin(), touched.end()};
    }

    void WorldCells::remember(const WrittenScene& written)
    {
        std::unordered_set<assets::AssetId> groups;

        for(const auto& [place, cell] : m_cells)
        {
            if(cell->info.groups)
                groups.insert(cell->info.groups->begin(), cell->info.groups->end());
        }

        m_saved.clear();
        m_groups.clear();
        m_savedCamera = written.activeCamera ? std::optional(written.objects[*written.activeCamera].saved.id) : std::nullopt;
        m_savedWorld = m_scene->getWorldSettings();

        for(size_t i = 0; i < written.objects.size(); ++i)
        {
            const assets::AssetId id = written.objects[i].saved.id;
            const WrittenEntity& entity = written.entities[i];
            m_saved.emplace(id, Saved{entity.entity, entity.hash, std::nullopt});

            if(groups.contains(id))
                m_groups.emplace(id, entity.matrix);
        }
    }
} //namespace vlx::engine
