#include "render_scene.hpp"

#include "engine/components/decal.hpp"
#include "engine/components/life_span.hpp"
#include "engine/components/light.hpp"
#include "engine/components/no_decals.hpp"
#include "engine/components/saved_object.hpp"
#include "engine/components/sky.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/components/wind.hpp"

#include "assets/binary_file.hpp"
#include "far/hidden_objects.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <type_traits>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_noMaterialSlot = 0xFFFFFFFFu;

        const float k_minConeAngle = math::radians(0.1f);
        const float k_maxConeAngle = math::radians(89.0f);

        uint64_t makeSortKey(bool masked, bool mirrored, bool doubleSided, bool shortIndices, bool subsurface, bool sways, bool translucent, bool ground, uint32_t meshIndex, uint32_t materialIndex)
        {
            return (uint64_t(masked) << 63) | (uint64_t(mirrored) << 62) | (uint64_t(doubleSided) << 61) | (uint64_t(shortIndices) << 60) | (uint64_t(subsurface) << 59) | (uint64_t(sways) << 58) | (uint64_t(translucent) << 57) | (uint64_t(ground) << 56) | (uint64_t(meshIndex & 0x00FFFFFFu) << 32) | materialIndex;
        }

        LightBounds makeSpotBounds(const math::Vec3& position, const math::Vec3& direction, float range, float outerAngle)
        {
            const float cosAngle = std::cos(outerAngle);

            if(outerAngle > math::radians(45.0f))
                return {position + direction * (range * cosAngle), range * std::sin(outerAngle)};

            const float radius = range / (2.0f * cosAngle);
            return {position + direction * radius, radius};
        }
    } //namespace

    RenderScene::RenderScene(gpu::Device& device, LookPipelines& looks) : m_looks(looks), m_objectTable(device, SceneTable::k_copiesWithPrevious), m_materialTable(device), m_boxValueTable(device), m_boundsTable(device), m_itemTable(device), m_levelTable(device), m_ownBoundsTable(device), m_instanceTable(device), m_itemGroupTable(device)
    {

    }

    void RenderScene::prepareLooks(Scene& scene, const AssetStore& assets)
    {
        const bool sways = willSway(scene);

        scene.each<components::StaticMesh>([&](Entity entity, const components::StaticMesh& staticMesh)
        {
            if(const Mesh* mesh = assets.get(staticMesh.mesh))
                prepareMesh(*mesh, entity.get<components::OwnMaterials>(), sways, assets);
        });

        scene.each<components::Decal>([&](Entity, const components::Decal& decal) { prepareMaterial(assets.findMaterial(decal.material.asset), nullptr, assets); });
    }

    bool RenderScene::prepareMesh(MeshId mesh, Scene* scene, const AssetStore& assets)
    {
        const Mesh* known = assets.get(mesh);
        return !known || prepareMesh(*known, nullptr, scene && willSway(*scene), assets);
    }

    bool RenderScene::prepareMesh(const Mesh& mesh, const components::OwnMaterials* ownMaterials, bool sways, const AssetStore& assets)
    {
        bool isReady = true;

        for(const MeshSection& section : mesh.sections)
        {
            const Material* material = assets.get(findMaterial(section, ownMaterials, assets));
            const ProgramId program = material ? findProgram(*material, assets) : ProgramId{};
            const MaterialKind kind = material ? getKind(*material, assets.getPrograms().get(program)) : MaterialKind{};

            isReady &= m_looks.prepare(makeMeshLook(mesh, kind, program, sways));
        }

        return isReady;
    }

    bool RenderScene::prepareMaterial(MaterialId material, Scene* scene, const AssetStore& assets)
    {
        const Material* known = assets.get(material);

        if(!known)
            return true;

        const ProgramId program = findProgram(*known, assets);

        if(known->alphaMode == assets::AlphaMode::Decal)
            return m_looks.prepare({.program = program, .decal = true});

        const MaterialKind kind = getKind(*known, assets.getPrograms().get(program));

        MeshLook look{program, kind.masked, kind.subsurface, false, kind.translucent};
        bool isReady = m_looks.prepare(look);

        if(scene && willSway(*scene))
        {
            look.sways = true;
            isReady &= m_looks.prepare(look);
        }

        return isReady;
    }

    bool RenderScene::willSway(Scene& scene)
    {
        const std::optional<components::Wind> wind = findFirst<components::Wind>(scene, "Wind", m_warnedExtraWinds);
        return wind && wind->strength > 0.0f;
    }

    bool RenderScene::isHoldingBack() const
    {
        return !m_waitingEntities.empty() || m_hasHiddenObjects;
    }

    void RenderScene::advance(float seconds)
    {
        constexpr float k_windLoop = 1024.0f;
        constexpr float k_gustLoop = 3072.0f;
        constexpr float k_fastestGusts = 12.0f;

        const math::Vec2 wind = m_wind.now.velocity;
        const math::Vec2 offset = m_gustOffset + wind * (seconds * k_fastestGusts / (std::hypot(wind.x, wind.y) + k_fastestGusts));

        m_materialClock.advance(seconds);
        m_windTime = std::fmod(m_windTime + seconds, k_windLoop);
        m_gustOffset = {std::fmod(offset.x, k_gustLoop), std::fmod(offset.y, k_gustLoop)};
    }

    void RenderScene::updateWind(Scene& scene)
    {
        const components::Wind wind = findFirst<components::Wind>(scene, "Wind", m_warnedExtraWinds).value_or(components::Wind{.strength = 0.0f});
        const float direction = math::radians(wind.direction);
        const bool hadWind = hasWind();

        m_wind.before = m_wind.now;
        m_wind.now.velocity = math::Vec2(std::cos(direction), std::sin(direction)) * std::max(wind.strength, 0.0f);
        m_wind.now.gustOffset = m_gustOffset;
        m_wind.now.time = m_windTime;
        m_wind.now.gusts = std::clamp(wind.gusts, 0.0f, 1.0f);

        if(hasWind() ? m_wind.now != m_wind.before : hadWind)
            ++m_windRevision;
    }

    bool RenderScene::hasWind() const
    {
        return m_wind.now.velocity != math::Vec2(0.0f) || m_wind.before.velocity != math::Vec2(0.0f);
    }

    void RenderScene::gather(Scene& scene, const AssetStore& assets, PlacedMeshes* placed, float emissiveStrength)
    {
        updateCells(scene);
        m_arrivedCells.leave(scene.getPresentCells(), m_gatheredFrom.scene != &scene);
        m_leftLooks = m_lightProbes ? makeLooks(m_arrivedCells.getLeft(), assets) : WorldLook::Cells();

        updateWind(scene);
        m_placed = placed;

        const bool knowsChanges = scene.takeChanges(m_sceneChanges);
        const GatheredFrom source{&scene, placed, assets.getMeshRevision(), emissiveStrength, hasWind()};
        const bool hasSameSource = source == m_gatheredFrom;

        m_gatheredFrom = source;
        m_onlyUpdated = knowsChanges && hasSameSource && updateObjects(scene, assets);

        if(m_onlyUpdated)
        {
            checkTransforms(scene);
        }
        else
        {
            gatherObjects(scene, assets);
            findOutdatedData();
        }

        m_presentCells = &scene.getPresentCells();
        m_arrivedCells.arrive(*m_presentCells, findCells(scene, m_waitingEntities));
        m_hasNewBounds |= m_cellRevision != m_presentCells->getRevision();
        m_cellRevision = m_presentCells->getRevision();
        m_cellAssignment = m_presentCells->getAssignment();

        m_hasHiddenObjects = !scene.storage<components::HiddenUntilComplete>().getEntities().empty();
        m_placedRevision = placed ? placed->getRevision() : 0;
        m_assetRevision = assets.getRevision();
        m_swapRevision = assets.getSwapRevision();
        m_sourceRevision = assets.getSourceRevision();

        markItems();
        gatherGround(scene);
        gatherSun(scene);
        gatherLights(scene);
        gatherDecals(scene, assets);

        m_lightProbes = findFirst<components::LightProbes>(scene, "Light Probes", m_warnedExtraLightProbes);
        m_fog = findFirst<components::Fog>(scene, "Fog", m_warnedExtraFogs);
    }

    bool RenderScene::updateObjects(Scene& scene, const AssetStore& assets)
    {
        findOutdatedObjects(scene);
        findOutdatedPlaced(assets);
        findReadyObjects(scene);
        findNewMaterials(assets);

        if(m_removedObjects.size() + m_outdatedEntities.size() + m_outdatedPlaced.size() > m_objectCount / 2)
            return false;

        const size_t objectSlots = m_objects.size();
        const size_t materialCount = m_materials.size();
        KnownParent parent;

        m_changes.clear();
        m_streamedChanges.clear();
        m_textureChanges.clear();
        m_newItems.clear();
        m_trackedObjects = 0;

        applyNewMaterials();

        for(const uint32_t object : m_removedObjects)
            removeObject(object);

        findMovedObjects(scene);

        for(const uint32_t object : m_movedObjects)
            moveObject(Entity(&scene, m_objects[object].entity), object, assets, parent);

        for(const uint32_t object : m_regroupedObjects)
            regroupObject(object);

        for(const EntityId entity : m_outdatedEntities)
            remakeObject(Entity(&scene, entity), assets, parent);

        for(const PlacedId placed : m_outdatedPlaced)
            remakePlaced(placed, assets);

        m_drawItems.add(m_items, m_newItems);

        if(m_drawItems.isWasteful())
            m_drawItems.rebuild(m_items);

        markNewMaterials(materialCount);
        removeLastHoles();
        m_trackedObjects = static_cast<uint32_t>(std::min({size_t(m_trackedObjects), objectSlots, m_objects.size()}));
        return true;
    }

    void RenderScene::findOutdatedObjects(Scene& scene)
    {
        m_removedObjects.clear();
        m_outdatedEntities.clear();

        for(const EntityId id : m_sceneChanges.restructured)
        {
            Entity entity(&scene, id);

            if(!entity.get<components::OwnMaterials>() && m_ownMaterials.erase(id.index) > 0 && entity.isValid())
                markOutdated(id);

            EntityLink& link = getLink(id);

            if(link.entity == id && !entity.get<components::StaticMesh>())
            {
                if(link.object != k_noObject)
                    m_removedObjects.push_back(link.object);

                link = {};
            }
            else if(entity.isValid())
            {
                m_sceneChanges.moved.push_back(id);

                if(link.object != k_noObject && m_objectData[link.object].receivesDecals() == (entity.get<components::NoDecals>() != nullptr))
                    markOutdated(id);

                if(const bool isHidden = HiddenObjects::isHidden(entity); link.entity == id && link.isHidden != isHidden)
                    markOutdated(id);
            }
        }

        findNewMeshes(scene);

        scene.each<components::OwnMaterials>([this](Entity entity, const components::OwnMaterials& materials)
        {
            const auto [known, isNew] = m_ownMaterials.try_emplace(entity.getId().index, materials);

            if(isNew || known->second != materials)
            {
                known->second = materials;
                markOutdated(entity.getId());
            }
        });

        scene.each<components::Terrain>([this](Entity entity, const components::Terrain& terrain)
        {
            const EntityLink& link = getLink(entity.getId());

            if(link.entity == entity.getId() && link.object != k_noObject && m_objects[link.object].steepAngle != getSteepAngle(terrain))
                markOutdated(entity.getId());
        });
    }

    void RenderScene::findReadyObjects(Scene& scene)
    {
        if(std::exchange(m_lookRevision, m_looks.getRevision()) == m_looks.getRevision())
            return;

        for(const EntityId id : std::exchange(m_waitingEntities, {}))
        {
            EntityLink& link = getLink(id);

            if(link.entity != id || !std::exchange(link.isWaiting, false))
                continue;

            if(Entity(&scene, id).isValid())
                markOutdated(id);
        }

        for(const PlacedId id : std::exchange(m_waitingPlaced, {}))
        {
            if(PlacedLink& link = getLink(id); link.id == id && std::exchange(link.isWaiting, false))
                markOutdated(id);
        }
    }

    void RenderScene::findOutdatedPlaced(const AssetStore& assets)
    {
        m_outdatedPlaced.clear();

        if(!m_placed || m_placed->getRevision() == m_placedRevision)
            return;

        for(PlacedLink& link : m_placedLinks)
        {
            const PlacedMesh* placed = m_placed->get(link.id);

            if(link.object != k_noObject && (!placed || !placed->isVisible))
                m_removedObjects.push_back(std::exchange(link.object, k_noObject));

            if(!placed)
                link = {};
        }

        m_placed->each([&](PlacedId id, const PlacedMesh& placed)
        {
            PlacedLink& link = getLink(id);
            const bool isNew = std::exchange(link.id, id) != id;

            if(placed.isVisible && link.object == k_noObject && !link.isWaiting)
                markOutdated(id);
            else if(const Mesh* mesh = isNew ? assets.get(placed.mesh) : nullptr)
                prepareMesh(*mesh, nullptr, false, assets);
        });
    }

    void RenderScene::findNewMeshes(Scene& scene)
    {
        static_assert(std::has_unique_object_representations_v<EntityId> && std::has_unique_object_representations_v<components::StaticMesh>, "Entities and meshes are compared byte by byte, so they must not have gaps");

        constexpr size_t k_blockSize = 256;

        const auto& storage = scene.storage<components::StaticMesh>();
        const std::span<const EntityId> entities = storage.getEntities();
        const std::span<const components::StaticMesh> meshes = storage.getComponents();

        m_knownEntities.resize(entities.size());
        m_knownMeshes.resize(meshes.size());

        for(size_t first = 0; first < entities.size(); first += k_blockSize)
        {
            const size_t count = std::min(k_blockSize, entities.size() - first);
            const bool hasSameEntities = std::memcmp(&entities[first], &m_knownEntities[first], count * sizeof(EntityId)) == 0;

            if(hasSameEntities && std::memcmp(&meshes[first], &m_knownMeshes[first], count * sizeof(components::StaticMesh)) == 0)
                continue;

            for(size_t i = first; i < first + count; ++i)
            {
                const EntityLink& link = getLink(entities[i]);

                if(link.entity != entities[i] || link.mesh != meshes[i].mesh)
                    markOutdated(entities[i]);

                m_knownEntities[i] = entities[i];
                m_knownMeshes[i] = meshes[i];
            }
        }
    }

    void RenderScene::findNewMaterials(const AssetStore& assets)
    {
        m_newMaterials.clear();
        m_changedObjects.clear();
        m_retexturedObjects.clear();
        m_regroupedObjects.clear();

        const bool hasNewAssets = assets.getRevision() != m_assetRevision;

        if(!hasNewAssets && assets.getSwapRevision() == m_swapRevision)
            return;

        m_materialChanges.assign(m_materials.size(), {});

        for(uint32_t slot = 0; slot < m_materials.size(); ++slot)
        {
            const KnownMaterial& known = m_knownMaterials[slot];

            if(!known.id.valid())
                continue;

            NewMaterial current = makeMaterial(slot, known.id, assets);
            MaterialChange& change = m_materialChanges[slot];

            change.kind = !current.known.id.valid() || current.known.kind != known.kind;
            change.look = !current.known.look.looksLike(known.look);
            change.textures = !current.known.look.usesSameTextures(known.look);
            change.program = current.known.program != known.program;

            const bool hasNewData = std::memcmp(&current.data, &m_materials[slot], sizeof(MaterialGpuData)) != 0 || !m_boxValues.contains(known.boxValues, current.boxValues);

            if(change.kind || change.look || change.program || hasNewData)
                m_newMaterials.push_back(std::move(current));
        }

        if(!hasNewAssets)
            return;

        for(uint32_t object = 0; object < m_objects.size(); ++object)
        {
            const RenderObject& current = m_objects[object];

            if(!current.exists() || getNumber(current) != object)
                continue;

            MaterialChange change{.kind = !assets.get(current.mesh)};

            const auto addMaterial = [&](uint32_t slot)
            {
                const MaterialChange& material = m_materialChanges[slot];
                change.kind |= material.kind;
                change.look |= material.look;
                change.textures |= material.textures;
                change.program |= material.program;
            };

            for(const DrawItem& item : std::span(m_items).subspan(current.firstItem, current.itemCount))
                addMaterial(item.materialIndex);

            if(current.hasSteepMaterial())
                addMaterial(current.steepMaterial);

            if(change.kind)
            {
                current.isPlaced() ? markOutdated(current.placed) : markOutdated(current.entity);
                continue;
            }

            if(change.look)
                m_changedObjects.push_back(object);
            else if(change.textures)
                m_retexturedObjects.push_back(object);

            if(change.program)
                m_regroupedObjects.push_back(object);
        }

        if(assets.getSourceRevision() == m_sourceRevision)
            return;

        for(const auto& [entity, materials] : m_ownMaterials)
        {
            if(entity < m_links.size() && m_links[entity].object != k_noObject)
                markOutdated(m_links[entity].entity);
        }
    }

    void RenderScene::applyNewMaterials()
    {
        for(const NewMaterial& material : m_newMaterials)
        {
            if(!material.known.id.valid())
            {
                m_materialSlots[m_knownMaterials[material.slot].id.index] = k_noMaterialSlot;
                m_freeMaterials.push_back(material.slot);
            }

            setMaterial(material);
            m_materialTable.markChanged(material.slot * sizeof(MaterialGpuData), sizeof(MaterialGpuData));
        }

        for(const uint32_t object : m_changedObjects)
            addChange(m_objects[object], getMovingBounds(object));

        for(const uint32_t object : m_retexturedObjects)
            m_textureChanges.push_back(getMovingBounds(object));
    }

    void RenderScene::markOutdated(EntityId entity)
    {
        if(!std::exchange(getLink(entity).isOutdated, true))
            m_outdatedEntities.push_back(entity);
    }

    void RenderScene::markOutdated(PlacedId placed)
    {
        if(!std::exchange(getLink(placed).isOutdated, true))
            m_outdatedPlaced.push_back(placed);
    }

    void RenderScene::moveObject(Entity entity, uint32_t object, const AssetStore& assets, KnownParent& parent)
    {
        const RenderObject& current = m_objects[object];
        const math::Mat4 model = getModelMatrix(entity, parent);

        if(current.itemCount > 0 && math::isMirrored(model) != m_items[current.firstItem].isMirrored())
            markOutdated(entity.getId());

        if(getLink(entity.getId()).isOutdated || std::memcmp(&model, &m_objectData[object].model, sizeof(math::Mat4)) == 0)
            return;

        const Mesh& mesh = *assets.get(current.mesh);
        const math::AABB bounds = math::transform(mesh.bounds, model);
        const ObjectGpuData data = makeObjectData(model, mesh, bounds, isPlant(m_objectData[object]), m_objectData[object].receivesDecals());

        if(isStreamed(current))
            m_objects[object].cell.reset();

        m_changes.push_back(getMovingBounds(object));

        if(std::memcmp(&bounds, &m_bounds[object], sizeof(math::AABB)) != 0)
            m_changes.push_back(addWindReach(bounds, data));

        m_objectData[object] = data;
        m_bounds[object] = bounds;
        markObject(object);
        m_trackedObjects = k_allObjects;
    }

    void RenderScene::remakeObject(Entity entity, const AssetStore& assets, KnownParent& parent)
    {
        EntityLink& link = getLink(entity.getId());
        link.isOutdated = false;

        const auto* staticMesh = entity.get<components::StaticMesh>();

        if(!staticMesh)
            return;

        const bool isNew = link.object == k_noObject;
        const bool hasNewMesh = isNew || link.mesh != staticMesh->mesh;
        const Mesh* mesh = assets.get(staticMesh->mesh);

        link.entity = entity.getId();
        link.mesh = staticMesh->mesh;
        link.isHidden = HiddenObjects::isHidden(entity);

        if(!mesh)
        {
            if(!isNew)
                removeObject(std::exchange(link.object, k_noObject));

            return;
        }

        if(link.isHidden)
        {
            prepareMesh(*mesh, findOwnMaterials(entity), hasWind(), assets);

            if(!isNew)
                removeObject(std::exchange(link.object, k_noObject));

            return;
        }

        const Source source = makeSource(entity, staticMesh->mesh, parent);

        if(isNew && !isReadyToShow(*mesh, source.ownMaterials, source.canSway, assets))
        {
            waitForLook(source.object);
            return;
        }

        if(isNew)
        {
            link.object = takeObject();
            ++m_objectCount;
        }
        else
        {
            addChange(source.object, getMovingBounds(link.object));
            removeItems(link.object);
        }

        const uint32_t object = link.object;
        const ObjectGpuData before = m_objectData[object];

        fillItems(source, *mesh, object, assets);

        if(hasNewMesh)
        {
            m_objectTable.copyToPrevious(object * sizeof(ObjectGpuData), sizeof(ObjectGpuData));
            return;
        }

        if(!isSamePlant(before, m_objectData[object]))
            ++m_plantRevision;

        if(std::memcmp(&before.model, &m_objectData[object].model, sizeof(math::Mat4)) != 0)
            m_trackedObjects = k_allObjects;
    }

    void RenderScene::remakePlaced(PlacedId id, const AssetStore& assets)
    {
        PlacedLink& link = getLink(id);
        link.isOutdated = false;

        if(link.object != k_noObject)
            removeObject(std::exchange(link.object, k_noObject));

        const PlacedMesh* placed = m_placed->get(id);
        const Mesh* mesh = placed && placed->isVisible ? assets.get(placed->mesh) : nullptr;

        if(!mesh)
            return;

        const Source source = makeSource(id, *placed);

        if(!isReadyToShow(*mesh, nullptr, source.canSway, assets))
        {
            waitForLook(source.object);
            return;
        }

        link.object = takeObject();
        ++m_objectCount;

        fillItems(source, *mesh, link.object, assets);
        m_objectTable.copyToPrevious(link.object * sizeof(ObjectGpuData), sizeof(ObjectGpuData));
    }

    void RenderScene::fillItems(const Source& source, const Mesh& mesh, uint32_t object, const AssetStore& assets)
    {
        const uint32_t firstItem = takeItems(static_cast<uint32_t>(mesh.sections.size()));

        fillObject(source, mesh, firstItem, assets);
        markObject(object);
        addChange(source.object, getMovingBounds(object));

        for(uint32_t i = 0; i < m_objects[object].itemCount; ++i)
            m_newItems.push_back(firstItem + i);
    }

    void RenderScene::regroupObject(uint32_t object)
    {
        const RenderObject& current = m_objects[object];

        if(!current.exists() || (current.isPlaced() ? getLink(current.placed).isOutdated : getLink(current.entity).isOutdated))
            return;

        for(uint32_t item = current.firstItem; item < current.firstItem + current.itemCount; ++item)
        {
            DrawItem& drawn = m_items[item];
            const KnownMaterial& material = m_knownMaterials[drawn.materialIndex];
            const ProgramId program = chooseProgram(current, {material.program, drawn.isMasked(), drawn.hasSubsurface(), drawn.sways(), drawn.isTranslucent(), false, drawn.isGround()}, material.id);

            if(drawn.program == program)
                continue;

            m_drawItems.remove(m_items, item);
            drawn.program = program;
            m_newItems.push_back(item);
        }
    }

    MeshLook RenderScene::makeMeshLook(const Mesh& mesh, const MaterialKind& kind, ProgramId program, bool hasWind)
    {
        const bool sways = hasWind && !mesh.isTerrain && (mesh.sway > 0.0f || kind.flutters);
        return {program, kind.masked, kind.subsurface, sways, kind.translucent, false, mesh.isTerrain && !kind.translucent};
    }

    const components::OwnMaterials* RenderScene::findOwnMaterials(Entity entity) const
    {
        return m_ownMaterials.empty() ? nullptr : entity.get<components::OwnMaterials>();
    }

    RenderScene::Source RenderScene::makeSource(Entity entity, MeshId mesh, KnownParent& parent) const
    {
        Source source;
        source.object.entity = entity.getId();
        source.object.mesh = mesh;
        source.model = getModelMatrix(entity, parent);
        source.ownMaterials = findOwnMaterials(entity);
        source.terrain = entity.get<components::Terrain>();
        source.receivesDecals = !entity.get<components::NoDecals>();

        if(const auto* saved = entity.get<components::SavedObject>())
            source.object.cell = saved->cell;

        return source;
    }

    RenderScene::Source RenderScene::makeSource(PlacedId id, const PlacedMesh& placed)
    {
        Source source;
        source.object.placed = id;
        source.object.mesh = placed.mesh;
        source.model = placed.matrix;
        source.canSway = false;
        return source;
    }

    bool RenderScene::isReadyToShow(const Mesh& mesh, const components::OwnMaterials* ownMaterials, bool canSway, const AssetStore& assets)
    {
        bool isReady = true;

        for(const MeshSection& section : mesh.sections)
        {
            const KnownMaterial& material = m_knownMaterials[getMaterialIndex(findMaterial(section, ownMaterials, assets), assets)];
            isReady &= m_looks.canShow(makeMeshLook(mesh, material.kind, material.program, canSway && hasWind()), material.id);
        }

        return isReady;
    }

    ProgramId RenderScene::chooseProgram(const RenderObject& object, const MeshLook& look, MaterialId material)
    {
        if(m_looks.canShow(look, material))
            return look.program;

        waitForLook(object);
        return {};
    }

    void RenderScene::waitForLook(const RenderObject& object)
    {
        if(object.isPlaced() && !std::exchange(getLink(object.placed).isWaiting, true))
            m_waitingPlaced.push_back(object.placed);

        if(!object.isPlaced() && !std::exchange(getLink(object.entity).isWaiting, true))
            m_waitingEntities.push_back(object.entity);
    }

    void RenderScene::removeObject(uint32_t object)
    {
        addChange(m_objects[object], getMovingBounds(object));
        removeItems(object);

        m_objects[object] = {};
        m_objectData[object] = {};
        m_bounds[object] = {};
        m_hasNewBounds = true;
        m_freeObjects.push_back(object);
        --m_objectCount;
    }

    void RenderScene::removeItems(uint32_t object)
    {
        const RenderObject& current = m_objects[object];

        if(current.itemCount == 0)
            return;

        for(uint32_t item = current.firstItem; item < current.firstItem + current.itemCount; ++item)
        {
            if(m_items[item].isTranslucent())
                std::erase(m_translucentItems, item);

            m_drawItems.remove(m_items, item);
            m_items[item] = {};
        }

        m_freeItems[current.itemCount].push_back(current.firstItem);
    }

    void RenderScene::removeLastHoles()
    {
        while(!m_objects.empty() && !m_objects.back().exists())
        {
            m_objects.pop_back();
            m_objectData.pop_back();
            m_bounds.pop_back();
        }
    }

    void RenderScene::markObject(uint32_t object)
    {
        m_objectTable.markChanged(object * sizeof(ObjectGpuData), sizeof(ObjectGpuData));
        m_boundsTable.markChanged(object * sizeof(math::AABB), sizeof(math::AABB));
        m_hasNewBounds = true;
    }

    void RenderScene::addChange(const RenderObject& object, const math::AABB& bounds)
    {
        (isStreamed(object) ? m_streamedChanges : m_changes).push_back(bounds);
    }

    bool RenderScene::isStreamed(const RenderObject& object) const
    {
        return object.isPlaced() || (object.cell && !m_arrivedCells.isTracked(*object.cell));
    }

    uint32_t RenderScene::takeObject()
    {
        while(!m_freeObjects.empty())
        {
            const uint32_t object = m_freeObjects.back();
            m_freeObjects.pop_back();

            if(object < m_objects.size() && !m_objects[object].exists())
                return object;
        }

        m_objects.emplace_back();
        m_objectData.emplace_back();
        m_bounds.emplace_back();
        return static_cast<uint32_t>(m_objects.size() - 1);
    }

    uint32_t RenderScene::takeItems(uint32_t count)
    {
        const auto free = m_freeItems.find(count);

        if(free != m_freeItems.end() && !free->second.empty())
        {
            const uint32_t first = free->second.back();
            free->second.pop_back();
            return first;
        }

        m_items.resize(m_items.size() + count);
        return static_cast<uint32_t>(m_items.size() - count);
    }

    void RenderScene::findMovedObjects(Scene& scene)
    {
        const auto add = [this](Entity entity)
        {
            if(!std::exchange(getLink(entity.getId()).isMoved, true))
                m_movedFamily.push_back(entity);
        };

        m_movedFamily.clear();
        m_movedObjects.clear();

        for(const EntityId entity : m_sceneChanges.moved)
            add(Entity(&scene, entity));

        for(size_t i = 0; i < m_movedFamily.size(); ++i)
        {
            const Entity entity = m_movedFamily[i];
            entity.eachChild(add);
        }

        for(const Entity entity : m_movedFamily)
        {
            EntityLink& link = getLink(entity.getId());
            link.isMoved = false;

            if(link.object != k_noObject)
                m_movedObjects.push_back(link.object);
        }
    }

    RenderScene::EntityLink& RenderScene::getLink(EntityId entity)
    {
        if(entity.index >= m_links.size())
            m_links.resize(entity.index + 1);

        return m_links[entity.index];
    }

    RenderScene::PlacedLink& RenderScene::getLink(PlacedId placed)
    {
        if(placed.index >= m_placedLinks.size())
            m_placedLinks.resize(placed.index + 1);

        return m_placedLinks[placed.index];
    }

    uint32_t& RenderScene::getNumber(const RenderObject& object)
    {
        return object.isPlaced() ? getLink(object.placed).object : getLink(object.entity).object;
    }

    void RenderScene::checkTransforms([[maybe_unused]] Scene& scene)
    {
#ifndef NDEBUG
        KnownParent parent;

        for(size_t i = 0; i < std::min(k_checksPerFrame, m_objects.size()); ++i)
        {
            m_nextCheck = (m_nextCheck + 1) % m_objects.size();

            if(!m_objects[m_nextCheck].entity.valid())
                continue;

            const math::Mat4 model = getModelMatrix(Entity(&scene, m_objects[m_nextCheck].entity), parent);

            if(std::memcmp(&model, &m_objectData[m_nextCheck].model, sizeof(math::Mat4)) != 0)
                VLX_ERROR("An object moved and the renderer did not notice. Call Entity::transform() every time, do not keep its reference for later frames");
        }
#endif
    }

    math::Mat4 RenderScene::getModelMatrix(Entity entity, KnownParent& parent)
    {
        const Entity above = entity.getParent();

        if(above.getId() != parent.entity)
        {
            parent.entity = above.getId();
            parent.world = above.getWorldMatrix();
        }

        const math::Mat4 local = entity.getTransform().matrix();
        return parent.entity.valid() ? parent.world * local : local;
    }

    ObjectGpuData RenderScene::makeObjectData(const math::Mat4& model, const Mesh& mesh, const math::AABB& bounds, bool isPlant, bool receivesDecals)
    {
        constexpr float k_lowestPlant = 0.01f;
        constexpr float k_fieldShape = 5.0f;

        const math::Mat3 normalMatrix = math::Mat3(math::transpose(math::inverse(model)));

        ObjectGpuData data;
        data.model = model;
        data.normalX = normalMatrix[0];
        data.normalY = normalMatrix[1];
        data.normalZ = normalMatrix[2];
        data.grid = mesh.grid;
        data.setReceivesDecals(receivesDecals);

        if(isPlant)
        {
            const math::Vec3 size = bounds.max - bounds.min;
            const float height = std::max(size.y, k_lowestPlant);
            const bool isField = std::max(size.x, size.z) > k_fieldShape * height;

            data.setSway(mesh.sway);
            data.foot = bounds.min.y;
            data.height = isField ? -height : height;
        }

        return data;
    }

    bool RenderScene::isPlant(const ObjectGpuData& data)
    {
        return data.height != 0.0f;
    }

    bool RenderScene::isSamePlant(const ObjectGpuData& a, const ObjectGpuData& b)
    {
        return a.getSway() == b.getSway() && isPlant(a) == isPlant(b);
    }

    math::AABB RenderScene::addWindReach(const math::AABB& bounds, const ObjectGpuData& data)
    {
        constexpr float k_farthestLean = 0.36f;
        constexpr float k_farthestFlutter = 0.061f;
        constexpr float k_softHeight = 1.5f;

        if(!isPlant(data))
            return bounds;

        const float height = std::abs(data.height);
        const float softness = std::max(1.0f - height / k_softHeight, 0.0f);
        const float lean = k_farthestLean * (1.0f + 0.8f * softness) * data.getSway() * height;
        const math::Vec3 reach = math::Vec3(lean, 0.0f, lean) + k_farthestFlutter;
        return {bounds.min - reach, bounds.max + reach};
    }

    void RenderScene::findOutdatedData()
    {
        m_objectTable.markChanges(std::as_bytes(std::span(m_previousObjectData)), std::as_bytes(std::span(m_objectData)));
        m_materialTable.markChanges(std::as_bytes(std::span(m_previousMaterials)), std::as_bytes(std::span(m_materials)));
        m_boxValueTable.markChanges(std::as_bytes(m_previousBoxValues.getAll()), std::as_bytes(m_boxValues.getAll()));
        m_boundsTable.markChanges(std::as_bytes(std::span(m_previousBounds)), std::as_bytes(std::span(m_bounds)));

        if(m_items != m_previousItems)
            m_drawItems.rebuild(m_items);

        trackObjects();
    }

    void RenderScene::trackObjects()
    {
        const size_t count = std::min(m_objects.size(), m_previousObjects.size());
        bool hasMoved = false;
        bool hasOtherPlants = false;

        for(size_t i = 0; i < count; ++i)
        {
            if(!m_objects[i].exists() || !m_objects[i].shows(m_previousObjects[i]))
                continue;

            hasMoved |= std::memcmp(&m_objectData[i].model, &m_previousObjectData[i].model, sizeof(math::Mat4)) != 0;
            hasOtherPlants |= !isSamePlant(m_objectData[i], m_previousObjectData[i]);
        }

        if(hasOtherPlants)
            ++m_plantRevision;

        m_trackedObjects = hasMoved ? static_cast<uint32_t>(count) : 0;

        for(size_t i = 0; i < m_trackedObjects; ++i)
        {
            if(m_objects[i].exists() && !m_objects[i].shows(m_previousObjects[i]))
                m_objectTable.copyToPrevious(i * sizeof(ObjectGpuData), sizeof(ObjectGpuData));
        }
    }

    bool RenderScene::upload(gpu::CommandList& commands, PlantLeans& plantLeans)
    {
        if(m_objectData.empty())
            return true;

        m_objectsAddress = m_objectTable.upload(commands, std::as_bytes(std::span(m_objectData)));
        m_previousObjectsAddress = m_objectTable.getPreviousAddress();
        m_materialsAddress = m_materialTable.upload(commands, std::as_bytes(std::span(m_materials)));
        m_boxValuesAddress = m_boxValueTable.upload(commands, std::as_bytes(m_boxValues.getAll()));

        const bool hasBoxValues = m_boxValuesAddress != 0 || m_boxValues.getAll().empty();
        return m_objectsAddress != 0 && m_materialsAddress != 0 && hasBoxValues && uploadWind(commands, plantLeans) && uploadItems(commands);
    }

    bool RenderScene::uploadWind(gpu::CommandList& commands, PlantLeans& plantLeans)
    {
        static_assert(sizeof(WindGpuData) == 80 && offsetof(WindState, time) == 16 && offsetof(WindGpuData, leans) == 64, "WindGpuData must match the Wind block in wind.glsl");

        m_windAddress = 0;

        if(!hasSwayingObjects())
            return true;

        const uint32_t objectCount = static_cast<uint32_t>(m_objectData.size());
        const gpu::FrameMemory memory = commands.allocateFrameMemory(sizeof(WindGpuData), 16);

        m_wind.leans = plantLeans.reserve(objectCount);

        if(!memory.valid() || m_wind.leans == 0)
            return false;

        std::memcpy(memory.data, &m_wind, sizeof(m_wind));
        m_windAddress = memory.deviceAddress;

        plantLeans.update(commands, {m_objectsAddress, m_previousObjectsAddress, m_windAddress, objectCount, getTrackedObjectCount()});
        return true;
    }

    bool RenderScene::uploadItems(gpu::CommandList& commands)
    {
        static_assert(sizeof(math::AABB) == 24 && sizeof(DrawItems::Item) == 20 && sizeof(DrawItems::Level) == 20 && sizeof(DrawItems::Group) == 12, "Item data must match the structs in cull_data.glsl");

        if(m_drawItems.getItems().empty())
            return true;

        m_boundsAddress = m_boundsTable.upload(commands, std::as_bytes(std::span(m_bounds)));
        m_itemsAddress = m_itemTable.upload(commands, std::as_bytes(m_drawItems.getItems()));
        m_levelsAddress = m_levelTable.upload(commands, std::as_bytes(m_drawItems.getLevels()));
        m_ownBoundsAddress = m_ownBoundsTable.upload(commands, std::as_bytes(m_drawItems.getOwnBounds()));
        m_instancesAddress = m_instanceTable.upload(commands, std::as_bytes(m_drawItems.getInstances()));
        m_itemGroupsAddress = m_itemGroupTable.upload(commands, std::as_bytes(m_drawItems.getGroups()));

        const bool hasOwnBounds = m_ownBoundsAddress != 0 || m_drawItems.getOwnBounds().empty();
        return m_boundsAddress != 0 && m_itemsAddress != 0 && m_levelsAddress != 0 && hasOwnBounds && m_instancesAddress != 0 && m_itemGroupsAddress != 0;
    }

    void RenderScene::markItems()
    {
        const DrawItems::Changes& changes = m_drawItems.getChanges();
        const size_t levelCount = m_drawItems.getLevels().size();
        const size_t boundsCount = m_drawItems.getOwnBounds().size();

        if(changes.everything)
        {
            m_itemTable.markAll();
            m_instanceTable.markAll();
            m_itemGroupTable.markAll();
        }

        if(changes.firstNewLevel < levelCount)
            m_levelTable.markChanged(changes.firstNewLevel * sizeof(DrawItems::Level), (levelCount - changes.firstNewLevel) * sizeof(DrawItems::Level));

        if(changes.firstNewBounds < boundsCount)
            m_ownBoundsTable.markChanged(changes.firstNewBounds * sizeof(math::AABB), (boundsCount - changes.firstNewBounds) * sizeof(math::AABB));

        for(const uint32_t slot : changes.slots)
        {
            m_itemTable.markChanged(slot * sizeof(DrawItems::Item), sizeof(DrawItems::Item));
            m_instanceTable.markChanged(slot * sizeof(InstanceGpuData), sizeof(InstanceGpuData));
        }

        m_drawItems.forgetChanges();
    }

    void RenderScene::findTextureNeeds(const TextureViewer& viewer, TextureNeeds& needs)
    {
        constexpr size_t k_objectsPerFrame = 1024;
        constexpr size_t k_framesPerRound = 16;

        const size_t count = std::max(k_objectsPerFrame, m_objects.size() / k_framesPerRound + 1);
        const size_t first = std::min(m_nextNeed, m_objects.size());
        const size_t last = std::min(first + count, m_objects.size());

        for(size_t object = first; object < last; ++object)
        {
            const RenderObject& current = m_objects[object];

            if(!current.exists() || current.itemCount == 0)
                continue;

            const math::Mat4& model = m_objectData[object].model;
            const float scale = std::max({math::length(math::Vec3(model[0])), math::length(math::Vec3(model[1])), math::length(math::Vec3(model[2]))});

            TextureNeed need;
            need.distance = viewer.getDistance(m_bounds[object]);
            need.isVisible = viewer.sees(m_bounds[object]);

            const float unitsPerPixel = scale > 0.0f ? viewer.getMetresPerPixel(need.distance) / scale : 0.0f;

            for(const DrawItem& item : std::span(m_items).subspan(current.firstItem, current.itemCount))
            {
                need.uvPerPixel = item.textureDensity * unitsPerPixel;
                needs.add(m_knownMaterials[item.materialIndex].id, need);
            }

            if(current.hasSteepMaterial())
                needs.add(m_knownMaterials[current.steepMaterial].id, need);
        }

        m_nextNeed = last;

        if(last < m_objects.size())
            return;

        m_nextNeed = 0;
        addDecalNeeds(viewer, needs);
        needs.finishRound();
    }

    void RenderScene::addDecalNeeds(const TextureViewer& viewer, TextureNeeds& needs) const
    {
        for(const RenderDecal& decal : m_decals)
        {
            TextureNeed need;
            need.distance = viewer.getDistance(decal.bounds);
            need.isVisible = viewer.sees(decal.bounds);
            need.uvPerPixel = viewer.getMetresPerPixel(need.distance) / decal.getWidth();
            needs.add(decal.material, need);
        }
    }

    LightBlockers RenderScene::countLightBlockers(const math::Vec3& viewer, float viewDistance, const DetailLimit& detail) const
    {
        const math::AABB area{viewer - math::Vec3(viewDistance), viewer + math::Vec3(viewDistance)};
        LightBlockers blockers;

        const auto getAllowedError = [&](const math::AABB& bounds)
        {
            const math::Vec3 gap = math::max(math::max(bounds.min - viewer, viewer - bounds.max), math::Vec3(0.0f));
            return detail.getAllowedError(math::length(gap));
        };

        for(size_t i = 0; i < m_objects.size(); ++i)
        {
            if(!math::intersects(area, m_bounds[i]))
                continue;

            const float objectError = getAllowedError(m_bounds[i]);
            const float scale = getScale(i);

            for(const DrawItem& item : std::span(m_items).subspan(m_objects[i].firstItem, m_objects[i].itemCount))
            {
                if(item.isTranslucent())
                    continue;

                float allowedError = objectError;

                if(item.ownBounds)
                {
                    const math::AABB ownBounds = math::transform(*item.ownBounds, m_objectData[i].model);

                    if(!math::intersects(area, ownBounds))
                        continue;

                    allowedError = getAllowedError(ownBounds);
                }

                blockers.triangles += item.chooseLevel(scale, allowedError).indexCount / 3;
                ++blockers.items;
            }
        }

        return blockers;
    }

    void RenderScene::findTranslucent(const math::Frustum& frustum, const DetailLimit& detail, std::vector<TranslucentDraw>& draws) const
    {
        constexpr float k_clearestRoughness = 0.02f;

        draws.clear();

        for(const uint32_t index : m_translucentItems)
        {
            const DrawItem& item = m_items[index];
            const math::AABB bounds = getMovingBounds(item.objectIndex);

            if(!item.geometry || !math::intersects(frustum, bounds))
                continue;

            const math::Vec3 gap = math::max(math::max(bounds.min - detail.viewer, detail.viewer - bounds.max), math::Vec3(0.0f));
            const float distance = math::length(gap);
            const SectionLevel level = item.chooseLevel(getScale(item.objectIndex), detail.getAllowedError(distance));
            const MaterialGpuData& material = m_materials[item.materialIndex];

            TranslucentDraw& draw = draws.emplace_back();
            draw.geometry = item.geometry;
            draw.indexType = item.getIndexType();
            draw.firstIndex = level.firstIndex;
            draw.indexCount = level.indexCount;
            draw.firstVertex = item.firstVertex;
            draw.instance = m_drawItems.getSlot(index);
            draw.object = item.objectIndex;
            draw.program = item.program;
            draw.mirrored = item.isMirrored();
            draw.doubleSided = item.isDoubleSided();
            draw.sways = item.sways();
            draw.scatters = material.roughness > k_clearestRoughness || m_knownMaterials[item.materialIndex].hasRoughnessBox;
            draw.bends = material.refraction > 1.0f && material.thickness > 0.0f;
            draw.thickness = material.thickness;
            draw.bounds = bounds;
            draw.distance = distance;
            draw.centerDistance = math::length(math::center(bounds) - detail.viewer);
        }

        std::ranges::sort(draws, [](const TranslucentDraw& a, const TranslucentDraw& b) { return a.isBehind(b); });
    }

    RenderScene::Changes RenderScene::findChanges()
    {
        if(m_onlyUpdated)
            return {m_changes, m_streamedChanges, m_textureChanges};

        m_changes.clear();
        m_streamedChanges.clear();
        m_textureChanges.clear();

        for(size_t i = 0; i < m_previousObjects.size(); ++i)
        {
            if(m_previousObjects[i].exists() && findCurrentObject(m_previousObjects[i]) == k_noObject)
                addChange(m_previousObjects[i], addWindReach(m_previousBounds[i], m_previousObjectData[i]));
        }

        for(size_t i = 0; i < m_objects.size(); ++i)
        {
            if(!m_objects[i].exists())
                continue;

            const uint32_t previous = findPreviousObject(m_objects[i]);
            const bool existed = previous != k_noObject;
            const bool samePlace = existed && std::memcmp(&m_bounds[i], &m_previousBounds[previous], sizeof(math::AABB)) == 0;

            if(samePlace && looksTheSame(i, previous))
            {
                if(!usesSameTextures(i, previous))
                    m_textureChanges.push_back(addWindReach(m_bounds[i], m_objectData[i]));

                continue;
            }

            if(existed)
                addChange(m_previousObjects[previous], addWindReach(m_previousBounds[previous], m_previousObjectData[previous]));

            if(!samePlace)
                addChange(m_objects[i], addWindReach(m_bounds[i], m_objectData[i]));
        }

        return {m_changes, m_streamedChanges, m_textureChanges};
    }

    const std::optional<math::AABB>& RenderScene::findSceneBounds()
    {
        if(!std::exchange(m_hasNewBounds, false))
            return m_sceneBounds;

        m_sceneBounds.reset();

        for(size_t i = 0; i < m_objects.size(); ++i)
        {
            if(m_objects[i].entity.valid())
                m_sceneBounds = m_sceneBounds ? math::merge(*m_sceneBounds, m_bounds[i]) : m_bounds[i];
        }

        if(!m_presentCells)
            return m_sceneBounds;

        for(const auto& [place, cell] : m_presentCells->getAll())
        {
            if(cell.bounds)
                m_sceneBounds = m_sceneBounds ? math::merge(*m_sceneBounds, *cell.bounds) : *cell.bounds;
        }

        return m_sceneBounds;
    }

    WorldLook RenderScene::makeLook(const AssetStore& assets) const
    {
        std::vector<SceneLook::Object> always;
        std::set<CellPlace> arrived;
        WorldLook::Cells cells;

        if(m_presentCells)
        {
            for(const auto& [place, cell] : m_presentCells->getAll())
            {
                if(m_arrivedCells.contains(place))
                    arrived.insert(place);
                else
                    cells.emplace(place, std::nullopt);
            }
        }

        for(size_t i = 0; i < m_objects.size(); ++i)
        {
            const std::optional<CellPlace>& cell = m_objects[i].cell;

            if(cell && (arrived.contains(*cell) || cells.contains(*cell)))
                continue;

            if(const std::optional<SceneLook::Object> look = makeObjectLook(i, assets))
                always.push_back(*look);
        }

        cells.merge(makeLooks(arrived, assets));
        return {SceneLook(std::move(always)), std::move(cells)};
    }

    WorldLook::Cells RenderScene::makeNewLooks(const AssetStore& assets) const
    {
        return makeLooks(m_arrivedCells.getNew(), assets);
    }

    const WorldLook::Cells& RenderScene::getLeftLooks() const
    {
        return m_leftLooks;
    }

    WorldLook::Cells RenderScene::makeLooks(const std::set<CellPlace>& cells, const AssetStore& assets) const
    {
        WorldLook::Cells looks;

        if(cells.empty())
            return looks;

        std::map<CellPlace, std::vector<SceneLook::Object>> objects;

        for(const CellPlace& place : cells)
            objects.emplace(place, std::vector<SceneLook::Object>());

        for(size_t i = 0; i < m_objects.size(); ++i)
        {
            const auto found = m_objects[i].cell ? objects.find(*m_objects[i].cell) : objects.end();

            if(found == objects.end())
                continue;

            if(const std::optional<SceneLook::Object> look = makeObjectLook(i, assets))
                found->second.push_back(*look);
        }

        for(auto& [place, found] : objects)
            looks.emplace(place, SceneLook(std::move(found)));

        return looks;
    }

    std::optional<SceneLook::Object> RenderScene::makeObjectLook(size_t index, const AssetStore& assets) const
    {
        const RenderObject& object = m_objects[index];

        if(!object.exists() || object.isPlaced())
            return std::nullopt;

        const math::AABB bounds = getMovingBounds(static_cast<uint32_t>(index));
        const Mesh* mesh = assets.get(object.mesh);

        if(!mesh)
            return SceneLook::Object{0, bounds};

        uint64_t checksum = assets::addToChecksum(mesh->source.value, mesh->name.data(), mesh->name.size());
        checksum = assets::addToChecksum(checksum, &mesh->primitive, sizeof(mesh->primitive));
        checksum = assets::addToChecksum(checksum, &mesh->detail, sizeof(mesh->detail));

        for(uint32_t item = object.firstItem; item < object.firstItem + object.itemCount; ++item)
        {
            const std::array<uint64_t, 2> section{m_items[item].indexCount, m_knownMaterials[m_items[item].materialIndex].look.checksum};
            checksum = assets::addToChecksum(checksum, section.data(), sizeof(section));
        }

        if(object.isGround)
        {
            const uint64_t steepLook = object.hasSteepMaterial() ? m_knownMaterials[object.steepMaterial].look.checksum : 0;
            checksum = assets::addToChecksum(checksum, &steepLook, sizeof(steepLook));
            checksum = assets::addToChecksum(checksum, &object.steepAngle, sizeof(object.steepAngle));
        }

        return SceneLook::Object{SceneLook::addPlace(checksum, m_objectData[index].model, mesh->bounds), bounds};
    }

    void RenderScene::updateCells(Scene& scene)
    {
        const PresentCells& present = scene.getPresentCells();

        if(m_gatheredFrom.scene != &scene || present.getAssignment() == m_cellAssignment)
            return;

        for(RenderObject& object : m_objects)
        {
            if(!object.entity.valid())
                continue;

            const auto* saved = Entity(&scene, object.entity).get<components::SavedObject>();
            object.cell = saved ? saved->cell : std::nullopt;
        }

        m_cellAssignment = present.getAssignment();
        m_arrivedCells.reset(present, findCells(scene, m_waitingEntities));
    }

    std::set<CellPlace> RenderScene::findCells(Scene& scene, std::span<const EntityId> entities)
    {
        std::set<CellPlace> cells;

        for(const EntityId entity : entities)
        {
            if(const auto* saved = Entity(&scene, entity).get<components::SavedObject>(); saved && saved->cell)
                cells.insert(*saved->cell);
        }

        return cells;
    }

    bool RenderScene::hasAllCells() const
    {
        return !m_presentCells || m_arrivedCells.getCount() == m_presentCells->getAll().size();
    }

    const PresentCells* RenderScene::getPresentCells() const
    {
        return m_presentCells;
    }

    const ArrivedCells& RenderScene::getArrivedCells() const
    {
        return m_arrivedCells;
    }

    bool RenderScene::looksTheSame(size_t object, size_t previousObject) const
    {
        const RenderObject& current = m_objects[object];
        const RenderObject& previous = m_previousObjects[previousObject];

        if(current.mesh != previous.mesh || current.isPlaced() != previous.isPlaced() || current.itemCount != previous.itemCount)
            return false;

        if(std::memcmp(&m_objectData[object].model, &m_previousObjectData[previousObject].model, sizeof(math::Mat4)) != 0)
            return false;

        if(current.steepAngle != previous.steepAngle || current.hasSteepMaterial() != previous.hasSteepMaterial())
            return false;

        if(current.hasSteepMaterial() && !m_knownMaterials[current.steepMaterial].look.looksLike(m_previousKnownMaterials[previous.steepMaterial].look))
            return false;

        for(uint32_t i = 0; i < current.itemCount; ++i)
        {
            const DrawItem& item = m_items[current.firstItem + i];
            const DrawItem& previousItem = m_previousItems[previous.firstItem + i];

            if(item.isMasked() != previousItem.isMasked() || item.isTranslucent() != previousItem.isTranslucent())
                return false;

            if(item.isMasked() && item.program != previousItem.program)
                return false;

            if(item.levelCount != previousItem.levelCount || item.errorScale != previousItem.errorScale)
                return false;

            if(!m_knownMaterials[item.materialIndex].look.looksLike(m_previousKnownMaterials[previousItem.materialIndex].look))
                return false;
        }

        return true;
    }

    bool RenderScene::usesSameTextures(size_t object, size_t previousObject) const
    {
        const RenderObject& current = m_objects[object];
        const RenderObject& previous = m_previousObjects[previousObject];

        for(uint32_t i = 0; i < current.itemCount; ++i)
        {
            const DrawItem& item = m_items[current.firstItem + i];
            const DrawItem& previousItem = m_previousItems[previous.firstItem + i];

            if(!m_knownMaterials[item.materialIndex].look.usesSameTextures(m_previousKnownMaterials[previousItem.materialIndex].look))
                return false;
        }

        return !current.hasSteepMaterial() || m_knownMaterials[current.steepMaterial].look.usesSameTextures(m_previousKnownMaterials[previous.steepMaterial].look);
    }

    bool RenderScene::hasTranslucent() const
    {
        return !m_translucentItems.empty();
    }

    float RenderScene::getScale(size_t object) const
    {
        const math::Mat4& model = m_objectData[object].model;
        return std::max({math::length(math::Vec3(model[0])), math::length(math::Vec3(model[1])), math::length(math::Vec3(model[2]))});
    }

    uint32_t RenderScene::getObjectCount() const
    {
        return m_objectCount;
    }

    std::span<const RenderLight> RenderScene::getLights() const
    {
        return m_lights;
    }

    std::span<const RenderDecal> RenderScene::getDecals() const
    {
        return m_decals;
    }

    const RenderSun& RenderScene::getSun() const
    {
        return m_sun;
    }

    const components::Sky& RenderScene::getSky() const
    {
        return m_sky;
    }

    const std::optional<components::LightProbes>& RenderScene::getLightProbes() const
    {
        return m_lightProbes;
    }

    const std::optional<components::Fog>& RenderScene::getFog() const
    {
        return m_fog;
    }

    const GroundGpuData& RenderScene::getGround() const
    {
        return m_ground;
    }

    bool RenderScene::hasMovedObjects() const
    {
        return m_trackedObjects > 0 && m_previousObjectsAddress != 0;
    }

    uint32_t RenderScene::getTrackedObjectCount() const
    {
        return hasMovedObjects() ? m_trackedObjects : 0;
    }

    bool RenderScene::hasSwayingObjects() const
    {
        return std::ranges::any_of(getBatches(), [](const DrawBatch& batch) { return batch.sways && batch.itemCount > 0; });
    }

    uint64_t RenderScene::getWindRevision() const
    {
        return m_windRevision;
    }

    uint64_t RenderScene::getPlantRevision() const
    {
        return m_plantRevision;
    }

    bool RenderScene::hasPlants(const math::Frustum& area) const
    {
        for(size_t i = 0; i < m_objectData.size(); ++i)
        {
            if(isPlant(m_objectData[i]) && math::intersects(area, addWindReach(m_bounds[i], m_objectData[i])))
                return true;
        }

        return false;
    }

    bool RenderScene::hasMovingHoles() const
    {
        return std::ranges::any_of(m_knownMaterials, &KnownMaterial::hasMovingHoles);
    }

    bool RenderScene::hasMovingHoles(const math::Frustum& area) const
    {
        if(!hasMovingHoles())
            return false;

        for(uint32_t i = 0; i < m_objects.size(); ++i)
        {
            const std::span<const DrawItem> items = std::span(m_items).subspan(m_objects[i].firstItem, m_objects[i].itemCount);
            const bool hasHoles = std::ranges::any_of(items, [this](const DrawItem& item) { return m_knownMaterials[item.materialIndex].hasMovingHoles; });

            if(hasHoles && math::intersects(area, getMovingBounds(i)))
                return true;
        }

        return false;
    }

    std::optional<uint32_t> RenderScene::findObject(EntityId entity) const
    {
        if(entity.index >= m_links.size() || m_links[entity.index].entity != entity || m_links[entity.index].object == k_noObject)
            return std::nullopt;

        return m_links[entity.index].object;
    }

    std::optional<uint32_t> RenderScene::findPlant(EntityId entity) const
    {
        const std::optional<uint32_t> object = findObject(entity);
        return object && isPlant(m_objectData[*object]) ? object : std::nullopt;
    }

    std::optional<uint32_t> RenderScene::findMaterialIndex(MaterialId material) const
    {
        if(material.index >= m_materialSlots.size() || m_materialSlots[material.index] == k_noMaterialSlot)
            return std::nullopt;

        const uint32_t slot = m_materialSlots[material.index];
        return m_knownMaterials[slot].id == material ? std::optional(slot) : std::nullopt;
    }

    math::AABB RenderScene::getMovingBounds(uint32_t object) const
    {
        return addWindReach(m_bounds[object], m_objectData[object]);
    }

    uint64_t RenderScene::getObjectsAddress() const
    {
        return m_objectsAddress;
    }

    uint64_t RenderScene::getPreviousObjectsAddress() const
    {
        return m_previousObjectsAddress;
    }

    uint64_t RenderScene::getMaterialsAddress() const
    {
        return m_materialsAddress;
    }

    uint64_t RenderScene::getBoxValuesAddress() const
    {
        return m_boxValuesAddress;
    }

    float RenderScene::getMaterialTime() const
    {
        return m_materialClock.getTime();
    }

    uint64_t RenderScene::getBoundsAddress() const
    {
        return m_boundsAddress;
    }

    uint64_t RenderScene::getItemsAddress() const
    {
        return m_itemsAddress;
    }

    uint64_t RenderScene::getLevelsAddress() const
    {
        return m_levelsAddress;
    }

    uint64_t RenderScene::getOwnBoundsAddress() const
    {
        return m_ownBoundsAddress;
    }

    uint64_t RenderScene::getInstancesAddress() const
    {
        return m_instancesAddress;
    }

    uint64_t RenderScene::getItemGroupsAddress() const
    {
        return m_itemGroupsAddress;
    }

    uint64_t RenderScene::getWindAddress() const
    {
        return m_windAddress;
    }

    MeshPushConstants RenderScene::makePushConstants(const math::Mat4& viewProjection, uint64_t sceneData) const
    {
        MeshPushConstants push;
        push.viewProjection = viewProjection;
        push.objects = m_objectsAddress;
        push.materials = m_materialsAddress;
        push.scene = sceneData;
        push.instances = m_instancesAddress;
        push.wind = m_windAddress;
        return push;
    }

    std::span<const DrawBatch> RenderScene::getBatches() const
    {
        return m_drawItems.getBatches();
    }

    uint32_t RenderScene::getItemCount() const
    {
        return static_cast<uint32_t>(m_drawItems.getItems().size());
    }

    uint32_t RenderScene::getItemGroupCount() const
    {
        return static_cast<uint32_t>(m_drawItems.getGroups().size());
    }

    bool RenderScene::hasSubsurface() const
    {
        return std::ranges::any_of(getBatches(), [](const DrawBatch& batch) { return batch.subsurface && batch.itemCount > 0; });
    }

    void RenderScene::gatherObjects(Scene& scene, const AssetStore& assets)
    {
        std::swap(m_links, m_previousLinks);
        std::swap(m_placedLinks, m_previousPlacedLinks);
        std::swap(m_objectData, m_previousObjectData);
        std::swap(m_bounds, m_previousBounds);
        std::swap(m_objects, m_previousObjects);
        std::swap(m_items, m_previousItems);
        std::swap(m_materials, m_previousMaterials);
        std::swap(m_knownMaterials, m_previousKnownMaterials);
        m_previousBoxValues = std::exchange(m_boxValues, {});

        m_objectData.clear();
        m_bounds.clear();
        m_hasNewBounds = true;
        m_objects.clear();
        m_items.clear();
        m_translucentItems.clear();
        m_materials.clear();
        m_links.assign(m_previousLinks.size(), {});
        m_placedLinks.assign(m_previousPlacedLinks.size(), {});
        m_waitingEntities.clear();
        m_waitingPlaced.clear();
        m_lookRevision = m_looks.getRevision();
        m_freeItems.clear();
        m_ownMaterials.clear();
        std::fill(m_materialSlots.begin(), m_materialSlots.end(), k_noMaterialSlot);

        m_materials.emplace_back().baseColorFactor = math::Vec4(0.8f, 0.8f, 0.8f, 1.0f);
        m_knownMaterials.assign(1, {});
        m_freeMaterials.clear();

        scene.each<components::OwnMaterials>([this](Entity entity, const components::OwnMaterials& materials) { m_ownMaterials.emplace(entity.getId().index, materials); });
        placeObjects(scene, assets);

        KnownParent parent;

        for(const RenderObject& object : m_shownObjects)
        {
            const Mesh& mesh = *assets.get(object.mesh);
            const Source source = object.isPlaced() ? makeSource(object.placed, *m_placed->get(object.placed)) : makeSource(Entity(&scene, object.entity), object.mesh, parent);
            fillObject(source, mesh, takeItems(static_cast<uint32_t>(mesh.sections.size())), assets);
        }
    }

    void RenderScene::placeObjects(Scene& scene, const AssetStore& assets)
    {
        constexpr size_t k_fewHoles = 1024;

        m_shownObjects.clear();
        m_freeObjects.clear();
        m_knownEntities.clear();
        m_knownMeshes.clear();

        const auto show = [&](const RenderObject& object, const Mesh& mesh, const components::OwnMaterials* ownMaterials)
        {
            if(findPreviousObject(object) != k_noObject || isReadyToShow(mesh, ownMaterials, !object.isPlaced(), assets))
                m_shownObjects.push_back(object);
            else
                waitForLook(object);
        };

        scene.each<components::StaticMesh>([&](Entity entity, const components::StaticMesh& staticMesh)
        {
            m_knownEntities.push_back(entity.getId());
            m_knownMeshes.push_back(staticMesh);

            EntityLink& link = getLink(entity.getId());
            link.entity = entity.getId();
            link.mesh = staticMesh.mesh;
            link.isHidden = HiddenObjects::isHidden(entity);

            if(const Mesh* mesh = assets.get(staticMesh.mesh); mesh && link.isHidden)
                prepareMesh(*mesh, findOwnMaterials(entity), hasWind(), assets);
            else if(mesh)
                show({.entity = entity.getId(), .mesh = staticMesh.mesh}, *mesh, findOwnMaterials(entity));
        });

        const auto placeMesh = [&](PlacedId id, const PlacedMesh& placed)
        {
            getLink(id).id = id;

            if(const Mesh* mesh = assets.get(placed.mesh); mesh && !placed.isVisible)
                prepareMesh(*mesh, nullptr, false, assets);
            else if(mesh)
                show({.placed = id, .mesh = placed.mesh}, *mesh, nullptr);
        };

        if(m_placed)
            m_placed->each(placeMesh);

        m_objectCount = static_cast<uint32_t>(m_shownObjects.size());

        if(m_previousObjects.size() <= k_fewHoles + 2 * size_t(m_objectCount))
        {
            m_objects.resize(m_previousObjects.size());
            m_objectData.resize(m_previousObjects.size());
            m_bounds.resize(m_previousObjects.size());

            for(const RenderObject& shown : m_shownObjects)
            {
                const uint32_t object = findPreviousObject(shown);

                if(object == k_noObject)
                    continue;

                getNumber(shown) = object;
                m_objects[object] = shown;
            }

            for(uint32_t object = static_cast<uint32_t>(m_objects.size()); object-- > 0;)
            {
                if(!m_objects[object].exists())
                    m_freeObjects.push_back(object);
            }
        }

        for(const RenderObject& shown : m_shownObjects)
        {
            uint32_t& object = getNumber(shown);

            if(object != k_noObject)
                continue;

            object = takeObject();
            m_objects[object] = shown;
        }

        removeLastHoles();
    }

    uint32_t RenderScene::findPreviousObject(const RenderObject& object) const
    {
        if(object.isPlaced())
        {
            const uint32_t index = object.placed.index;
            return index < m_previousPlacedLinks.size() && m_previousPlacedLinks[index].id == object.placed ? m_previousPlacedLinks[index].object : k_noObject;
        }

        const uint32_t index = object.entity.index;
        return index < m_previousLinks.size() && m_previousLinks[index].entity == object.entity ? m_previousLinks[index].object : k_noObject;
    }

    uint32_t RenderScene::findCurrentObject(const RenderObject& object) const
    {
        if(object.isPlaced())
        {
            const uint32_t index = object.placed.index;
            return index < m_placedLinks.size() && m_placedLinks[index].id == object.placed ? m_placedLinks[index].object : k_noObject;
        }

        const uint32_t index = object.entity.index;
        return index < m_links.size() && m_links[index].entity == object.entity ? m_links[index].object : k_noObject;
    }

    void RenderScene::fillObject(const Source& source, const Mesh& mesh, uint32_t firstItem, const AssetStore& assets)
    {
        const uint32_t object = getNumber(source.object);
        const math::AABB bounds = math::transform(mesh.bounds, source.model);
        const bool isMirrored = math::isMirrored(source.model);
        const bool sways = source.canSway && hasWind();

        const bool usesLevels = mesh.detail != DetailLevel::Full;
        const float errorScale = usesLevels ? 1.0f / getAllowedPixels(mesh.detail) : 1.0f;
        const bool hasShortIndices = mesh.indexType == gpu::IndexType::Uint16;
        const uint32_t sectionCount = static_cast<uint32_t>(mesh.sections.size());
        bool isPlant = source.canSway && mesh.sway > 0.0f;

        for(uint32_t i = 0; i < sectionCount; ++i)
        {
            const MeshSection& section = mesh.sections[i];
            const uint32_t materialIndex = getMaterialIndex(findMaterial(section, source.ownMaterials, assets), assets);
            const MaterialKind kind = m_knownMaterials[materialIndex].kind;
            const MeshLook look = makeMeshLook(mesh, kind, m_knownMaterials[materialIndex].program, sways);
            const uint32_t levelCount = usesLevels ? static_cast<uint32_t>(section.levels.size()) : 0;

            const uint64_t key = makeSortKey(kind.masked, isMirrored, kind.doubleSided, hasShortIndices, kind.subsurface, look.sways, kind.translucent, look.ground, source.object.mesh.index, materialIndex);

            m_items[firstItem + i] = {key, mesh.geometry.get(), section.levels.data(), section.bounds ? &*section.bounds : nullptr, levelCount, mesh.firstVertex + section.vertexOffset, section.firstIndex, section.indexCount, section.groups, materialIndex, object, source.object.mesh, i, errorScale, section.textureDensity, chooseProgram(source.object, look, m_knownMaterials[materialIndex].id)};
            isPlant |= source.canSway && !mesh.isTerrain && kind.flutters;

            if(kind.translucent)
                m_translucentItems.push_back(firstItem + i);
        }

        m_objects[object] = source.object;
        m_objects[object].firstItem = firstItem;
        m_objects[object].itemCount = sectionCount;
        m_objects[object].isGround = mesh.isTerrain;
        m_objectData[object] = makeObjectData(source.model, mesh, bounds, isPlant, source.receivesDecals);
        m_bounds[object] = bounds;
        findSteepMaterial(source, object, assets);
    }

    float RenderScene::getSteepAngle(const components::Terrain& terrain)
    {
        using components::Terrain;
        return terrain.steepAngle >= Terrain::k_smallestAngle ? std::min(terrain.steepAngle, Terrain::k_largestAngle) : Terrain::k_smallestAngle;
    }

    void RenderScene::findSteepMaterial(const Source& source, uint32_t object, const AssetStore& assets)
    {
        if(!source.terrain)
            return;

        m_objects[object].steepAngle = getSteepAngle(*source.terrain);

        const assets::AssetReference* file = source.ownMaterials ? source.ownMaterials->find(components::Terrain::k_steepMaterial) : nullptr;
        const MaterialId material = file ? assets.findMaterial(file->asset) : MaterialId{};

        if(m_objects[object].isGround && assets.get(material))
            m_objects[object].steepMaterial = getMaterialIndex(material, assets);
    }

    void RenderScene::gatherGround(Scene& scene)
    {
        m_ground = {};
        bool isFound = false;

        scene.each<components::Terrain>([&](Entity entity, const components::Terrain&)
        {
            const EntityLink& link = getLink(entity.getId());

            if(isFound || link.entity != entity.getId() || link.object == k_noObject || !m_objects[link.object].isGround)
                return;

            const RenderObject& ground = m_objects[link.object];
            isFound = true;
            m_ground = GroundGpuData::make(ground.steepMaterial, ground.steepAngle, m_items[ground.firstItem].textureDensity);
        });
    }

    void RenderScene::gatherSun(Scene& scene)
    {
        m_sun = {};
        m_sky = {};
        uint32_t sunCount = 0;

        scene.each<components::DirectionalLight>([&](Entity entity, const components::DirectionalLight& light)
        {
            if(sunCount++ > 0)
                return;

            m_sun.direction = math::normalize(entity.getWorldRotation() * math::Vec3(0.0f, 0.0f, 1.0f));
            m_sun.illuminance = light.color * light.illuminance;
            m_sun.castShadow = light.castShadow;
        });

        uint32_t skyCount = 0;

        scene.each<components::Sky>([&](Entity, const components::Sky& sky)
        {
            if(skyCount++ == 0)
                m_sky = sky;
        });

        m_sun.diskSize = std::clamp(m_sky.sunDiskSize, 0.05f, 20.0f);

        if(sunCount > 1 && !m_warnedExtraSuns)
        {
            VLX_WARN("Scene has {} directional lights, only the first one is used", sunCount);
            m_warnedExtraSuns = true;
        }
    }

    template<typename Component>
    std::optional<Component> RenderScene::findFirst(Scene& scene, const char* name, bool& warnedExtra)
    {
        std::optional<Component> first;
        uint32_t count = 0;

        scene.each<Component>([&](Entity, const Component& component)
        {
            if(count++ == 0)
                first = component;
        });

        if(count > 1 && !warnedExtra)
        {
            VLX_WARN("Scene has {} {} components, only the first one is used", count, name);
            warnedExtra = true;
        }

        return first;
    }

    void RenderScene::gatherLights(Scene& scene)
    {
        m_lights.clear();

        scene.each<components::PointLight>([&](Entity entity, const components::PointLight& component)
        {
            RenderLight& light = m_lights.emplace_back();
            light.entity = entity.getId();
            light.type = LightType::Point;
            light.position = entity.getWorldPosition();
            light.intensity = component.color * component.intensity;
            light.range = component.range;
            light.castShadow = component.castShadow;
            light.bounds = {light.position, light.range};
        });

        scene.each<components::SpotLight>([&](Entity entity, const components::SpotLight& component)
        {
            RenderLight& light = m_lights.emplace_back();
            light.entity = entity.getId();
            light.type = LightType::Spot;
            light.position = entity.getWorldPosition();
            light.direction = math::normalize(entity.getWorldRotation() * math::Vec3(0.0f, 0.0f, -1.0f));
            light.intensity = component.color * component.intensity;
            light.range = component.range;
            light.outerAngle = std::clamp(component.outerConeAngle, k_minConeAngle, k_maxConeAngle);
            light.innerAngle = std::clamp(component.innerConeAngle, 0.0f, light.outerAngle);
            light.castShadow = component.castShadow;
            light.bounds = makeSpotBounds(light.position, light.direction, light.range, light.outerAngle);
        });
    }

    void RenderScene::gatherDecals(Scene& scene, const AssetStore& assets)
    {
        constexpr float k_smallestVolume = 1e-12f;

        const size_t materialCount = m_materials.size();
        m_decals.clear();

        if(m_objectCount == 0)
            return;

        scene.each<components::Decal>([&](Entity entity, const components::Decal& decal)
        {
            const MaterialId id = assets.findMaterial(decal.material.asset);
            const Material* material = assets.get(id);

            if(!material || material->alphaMode != assets::AlphaMode::Decal)
                return;

            const math::Mat4 box = decal.getBox(entity.getWorldMatrix());

            if(!(std::abs(math::determinant(math::Mat3(box))) > k_smallestVolume))
                return;

            const uint32_t materialIndex = getMaterialIndex(id, assets);
            const ProgramId program = m_knownMaterials[materialIndex].program;

            if(!m_looks.canShow({.program = program, .decal = true}, id))
                return;

            RenderDecal& added = m_decals.emplace_back(RenderDecal{box, math::transform(math::AABB{math::Vec3(-0.5f), math::Vec3(0.5f)}, box), decal.sortOrder, materialIndex, id, program, decal.fadeAngle, decal.softEnds, decal.fadeScreenSize});
            added.entity = entity.getId().index;

            if(const auto* life = entity.get<components::LifeSpan>())
            {
                added.strength = life->getStrength();
                added.age = life->age;
            }
        });

        std::ranges::stable_sort(m_decals, [](const RenderDecal& a, const RenderDecal& b) { return a.isBelow(b); });
        markNewMaterials(materialCount);
    }

    void RenderScene::markNewMaterials(size_t firstNew)
    {
        if(m_materials.size() > firstNew)
            m_materialTable.markChanged(firstNew * sizeof(MaterialGpuData), (m_materials.size() - firstNew) * sizeof(MaterialGpuData));
    }

    RenderScene::MaterialKind RenderScene::getKind(const Material& material, const SceneProgram* program)
    {
        const bool isTranslucent = material.alphaMode == assets::AlphaMode::Translucent;
        const bool hasSubsurface = material.subsurface > 0.0f || (program && program->hasSubsurface);
        return {material.alphaMode == assets::AlphaMode::Mask, material.doubleSided, hasSubsurface && !isTranslucent, isTranslucent, material.flutter > 0.0f};
    }

    ProgramId RenderScene::findProgram(const Material& material, const AssetStore& assets)
    {
        if(!material.usesProgram())
            return {};

        const ProgramId id = assets.getPrograms().find(material.shader);
        const SceneProgram* program = assets.getPrograms().get(id);

        if(!program || program->valueCount == material.shaderValues.size())
            return id;

        VLX_ERROR("Material {} has {} box values, but its shader reads {}", material.name, material.shaderValues.size(), program->valueCount);
        return {};
    }

    MaterialId RenderScene::findMaterial(const MeshSection& section, const components::OwnMaterials* ownMaterials, const AssetStore& assets)
    {
        return ownMaterials ? ownMaterials->replace(section.material, assets) : section.material;
    }

    uint32_t RenderScene::getMaterialIndex(MaterialId id, const AssetStore& assets)
    {
        if(!assets.get(id))
            return 0;

        if(id.index >= m_materialSlots.size())
            m_materialSlots.resize(id.index + 1, k_noMaterialSlot);

        uint32_t& slot = m_materialSlots[id.index];

        if(slot != k_noMaterialSlot)
            return slot;

        if(m_freeMaterials.empty())
        {
            slot = static_cast<uint32_t>(m_materials.size());
            m_materials.emplace_back();
            m_knownMaterials.emplace_back();
        }
        else
        {
            slot = m_freeMaterials.back();
            m_freeMaterials.pop_back();
            m_materialTable.markChanged(slot * sizeof(MaterialGpuData), sizeof(MaterialGpuData));
        }

        setMaterial(makeMaterial(slot, id, assets));
        return slot;
    }

    RenderScene::NewMaterial RenderScene::makeMaterial(uint32_t slot, MaterialId materialId, const AssetStore& assets) const
    {
        NewMaterial made{.slot = slot};
        const Material* material = assets.get(materialId);

        if(!material)
            return made;

        const ProgramId id = findProgram(*material, assets);
        const SceneProgram* program = assets.getPrograms().get(id);

        made.data = MaterialGpuData::make(*material, assets, m_gatheredFrom.emissiveStrength);
        made.data.firstBoxValue = m_knownMaterials[slot].boxValues.first;
        made.known = {materialId, getKind(*material, program), makeMaterialLook(*material, program, made.data, assets), id, program && program->hasRoughness, program && program->movesHoles && material->alphaMode == assets::AlphaMode::Mask};

        if(program)
            made.boxValues = BoxValueGpuData::make(*material, assets);

        return made;
    }

    void RenderScene::setMaterial(const NewMaterial& material)
    {
        const BoxValues::Range range = m_boxValues.replace(m_knownMaterials[material.slot].boxValues, material.boxValues);

        m_materials[material.slot] = material.data;
        m_materials[material.slot].firstBoxValue = range.first;
        m_knownMaterials[material.slot] = material.known;
        m_knownMaterials[material.slot].boxValues = range;

        if(range.count > 0)
            m_boxValueTable.markChanged(range.first * sizeof(BoxValueGpuData), range.count * sizeof(BoxValueGpuData));
    }

    MaterialLook RenderScene::makeMaterialLook(const Material& material, const SceneProgram* program, const MaterialGpuData& data, const AssetStore& assets)
    {
        const auto getTexture = [&assets](TextureId id) { return MaterialLook::Texture{assets.getLook(id), assets.getTiling(id)}; };
        MaterialLook look = MaterialLook::make(data, material.alphaMode, {getTexture(material.baseColor), getTexture(material.normal), getTexture(material.orm), getTexture(material.emissive)});

        if(!program || material.alphaMode == assets::AlphaMode::Translucent)
            return look;

        std::vector<MaterialLook::Box> boxes;
        boxes.reserve(material.shaderValues.size());

        for(const ShaderValue& value : material.shaderValues)
            boxes.push_back({value.value, value.texture ? getTexture(*value.texture) : MaterialLook::Texture{}});

        look.addBoxes(program->setup, boxes);
        return look;
    }
} //namespace vlx::engine
