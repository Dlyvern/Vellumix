#include "render_scene.hpp"

#include "engine/components/light.hpp"
#include "engine/components/sky.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/components/wind.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>
#include <tuple>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_noTexture = 0xFFFFFFFFu;
        constexpr uint32_t k_noMaterialSlot = 0xFFFFFFFFu;

        const float k_minConeAngle = math::radians(0.1f);
        const float k_maxConeAngle = math::radians(89.0f);

        uint64_t makeSortKey(bool masked, bool mirrored, bool doubleSided, bool shortIndices, bool subsurface, bool sways, bool transparent, uint32_t meshIndex, uint32_t materialIndex)
        {
            return (uint64_t(masked) << 63) | (uint64_t(mirrored) << 62) | (uint64_t(doubleSided) << 61) | (uint64_t(shortIndices) << 60) | (uint64_t(subsurface) << 59) | (uint64_t(sways) << 58) | (uint64_t(transparent) << 57) | (uint64_t(meshIndex & 0x01FFFFFFu) << 32) | materialIndex;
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

    RenderScene::RenderScene(gpu::Device& device) : m_objectTable(device, SceneTable::k_copiesWithPrevious), m_materialTable(device), m_boundsTable(device), m_itemTable(device), m_levelTable(device), m_instanceTable(device), m_itemGroupTable(device)
    {

    }

    void RenderScene::advanceWind(float seconds)
    {
        constexpr float k_windLoop = 1024.0f;
        constexpr float k_gustLoop = 3072.0f;
        constexpr float k_fastestGusts = 12.0f;

        const math::Vec2 wind = m_wind.now.velocity;
        const math::Vec2 offset = m_gustOffset + wind * (seconds * k_fastestGusts / (std::hypot(wind.x, wind.y) + k_fastestGusts));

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

    void RenderScene::gather(Scene& scene, const AssetStore& assets, float emissiveStrength)
    {
        updateWind(scene);

        const bool knowsMoves = scene.takeMovedEntities(m_movedEntities);
        const GatheredFrom source{&scene, scene.getRevision(), assets.getRevision(), emissiveStrength, hasWind()};

        m_onlyMoved = knowsMoves && source == m_gatheredFrom && hasSameMeshes(scene) && updateMovedObjects(scene, assets);

        if(m_onlyMoved)
        {
            checkTransforms(scene);
        }
        else
        {
            gatherObjects(scene, assets, emissiveStrength);
            sortItems();
            findOutdatedData();

            if(source.assetRevision != m_gatheredFrom.assetRevision && !std::ranges::equal(m_objectData, m_previousObjectData, isSamePlant))
                ++m_plantRevision;

            m_gatheredFrom = source;
        }

        gatherSun(scene);
        gatherLights(scene);

        m_lightProbes = findFirst<components::LightProbes>(scene, "Light Probes", m_warnedExtraLightProbes);
        m_fog = findFirst<components::Fog>(scene, "Fog", m_warnedExtraFogs);
    }

    bool RenderScene::hasSameMeshes(Scene& scene) const
    {
        bool same = true;
        size_t index = 0;

        scene.each<components::StaticMesh>([&](Entity, const components::StaticMesh& staticMesh)
        {
            same &= index < m_meshes.size() && m_meshes[index] == staticMesh.mesh;
            ++index;
        });

        return same && index == m_meshes.size();
    }

    bool RenderScene::updateMovedObjects(Scene& scene, const AssetStore& assets)
    {
        findMovedObjects(scene);

        KnownParent parent;

        for(MovedObject& moved : m_movedObjects)
        {
            const RenderObject& object = m_objects[moved.object];
            moved.model = getModelMatrix(Entity(&scene, object.entity), parent);

            if(object.itemCount > 0 && math::isMirrored(moved.model) != m_items[object.firstItem].isMirrored())
                return false;
        }

        m_changes.clear();
        m_trackedObjects = 0;

        for(const MovedObject& moved : m_movedObjects)
        {
            const size_t object = moved.object;

            if(std::memcmp(&moved.model, &m_objectData[object].model, sizeof(math::Mat4)) == 0)
                continue;

            const Mesh& mesh = *assets.get(m_objects[object].mesh);
            const math::AABB bounds = math::transform(mesh.bounds, moved.model);
            const ObjectGpuData data = makeObjectData(moved.model, mesh, bounds, isPlant(m_objectData[object]));

            m_changes.push_back(addWindReach(m_bounds[object], m_objectData[object]));

            if(std::memcmp(&bounds, &m_bounds[object], sizeof(math::AABB)) != 0)
                m_changes.push_back(addWindReach(bounds, data));

            m_objectData[object] = data;
            m_bounds[object] = bounds;
            m_objectTable.markChanged(object * sizeof(ObjectGpuData), sizeof(ObjectGpuData));
            m_boundsTable.markChanged(object * sizeof(math::AABB), sizeof(math::AABB));
            m_trackedObjects = static_cast<uint32_t>(m_objects.size());
        }

        return true;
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

        for(const EntityId entity : m_movedEntities)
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
                m_movedObjects.push_back({link.object});
        }
    }

    RenderScene::EntityLink& RenderScene::getLink(EntityId entity)
    {
        if(entity.index >= m_links.size())
            m_links.resize(entity.index + 1);

        return m_links[entity.index];
    }

    void RenderScene::checkTransforms([[maybe_unused]] Scene& scene)
    {
#ifndef NDEBUG
        KnownParent parent;

        for(size_t i = 0; i < std::min(k_checksPerFrame, m_objects.size()); ++i)
        {
            m_nextCheck = (m_nextCheck + 1) % m_objects.size();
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

    RenderScene::ObjectGpuData RenderScene::makeObjectData(const math::Mat4& model, const Mesh& mesh, const math::AABB& bounds, bool isPlant)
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

        if(isPlant)
        {
            const math::Vec3 size = bounds.max - bounds.min;
            const float height = std::max(size.y, k_lowestPlant);
            const bool isField = std::max(size.x, size.z) > k_fieldShape * height;

            data.sway = mesh.sway;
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
        return a.sway == b.sway && isPlant(a) == isPlant(b);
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
        const float lean = k_farthestLean * (1.0f + 0.8f * softness) * data.sway * height;
        const math::Vec3 reach = math::Vec3(lean, 0.0f, lean) + k_farthestFlutter;
        return {bounds.min - reach, bounds.max + reach};
    }

    void RenderScene::findOutdatedData()
    {
        const bool objectsChanged = m_objectTable.markChanges(std::as_bytes(std::span(m_previousObjectData)), std::as_bytes(std::span(m_objectData)));

        m_materialTable.markChanges(std::as_bytes(std::span(m_previousMaterials)), std::as_bytes(std::span(m_materials)));
        m_boundsTable.markChanges(std::as_bytes(std::span(m_previousBounds)), std::as_bytes(std::span(m_bounds)));

        m_trackedObjects = objectsChanged ? countTrackedObjects() : 0;
    }

    uint32_t RenderScene::countTrackedObjects() const
    {
        const auto isSameObject = [](const RenderObject& current, const RenderObject& previous) { return current.entity == previous.entity && current.mesh == previous.mesh; };
        const auto end = std::mismatch(m_objects.begin(), m_objects.end(), m_previousObjects.begin(), m_previousObjects.end(), isSameObject).first;

        return static_cast<uint32_t>(end - m_objects.begin());
    }

    bool RenderScene::upload(gpu::CommandList& commands, PlantLeans& plantLeans)
    {
        if(m_objectData.empty())
            return true;

        m_objectsAddress = m_objectTable.upload(commands, std::as_bytes(std::span(m_objectData)));
        m_previousObjectsAddress = m_objectTable.getPreviousAddress();
        m_materialsAddress = m_materialTable.upload(commands, std::as_bytes(std::span(m_materials)));

        return m_objectsAddress != 0 && m_materialsAddress != 0 && uploadWind(commands, plantLeans) && uploadItems(commands);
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
        static_assert(sizeof(math::AABB) == 24 && sizeof(ItemGpuData) == 16 && sizeof(LevelGpuData) == 20 && sizeof(InstanceGpuData) == 8 && sizeof(ItemGroupGpuData) == 12, "Item data must match the structs in cull_data.glsl");

        if(m_itemData.empty())
            return true;

        m_boundsAddress = m_boundsTable.upload(commands, std::as_bytes(std::span(m_bounds)));
        m_itemsAddress = m_itemTable.upload(commands, std::as_bytes(std::span(m_itemData)));
        m_levelsAddress = m_levelTable.upload(commands, std::as_bytes(std::span(m_levelData)));
        m_instancesAddress = m_instanceTable.upload(commands, std::as_bytes(std::span(m_instanceData)));
        m_itemGroupsAddress = m_itemGroupTable.upload(commands, std::as_bytes(std::span(m_itemGroups)));

        return m_boundsAddress != 0 && m_itemsAddress != 0 && m_levelsAddress != 0 && m_instancesAddress != 0 && m_itemGroupsAddress != 0;
    }

    void RenderScene::sortItems()
    {
        constexpr uint32_t k_startsObject = 1;
        constexpr uint32_t k_transparent = 2;
        constexpr uint32_t k_doubleSided = 4;
        constexpr uint32_t k_sways = 8;

        if(m_items == m_previousItems)
            return;

        m_drawOrder.resize(m_items.size());
        std::iota(m_drawOrder.begin(), m_drawOrder.end(), 0u);

        std::sort(m_drawOrder.begin(), m_drawOrder.end(), [this](uint32_t a, uint32_t b)
        {
            return std::tie(m_items[a].sortKey, m_items[a].firstIndex, a) < std::tie(m_items[b].sortKey, m_items[b].firstIndex, b);
        });

        m_batches.clear();
        m_itemData.clear();
        m_levelData.clear();
        m_instanceData.clear();
        m_itemGroups.clear();

        const DrawItem* previous = nullptr;
        uint32_t firstLevel = 0;

        for(const uint32_t index : m_drawOrder)
        {
            const DrawItem& item = m_items[index];

            if(!previous || previous->geometry != item.geometry || previous->getIndexType() != item.getIndexType() || previous->firstIndex != item.firstIndex || previous->indexCount != item.indexCount)
            {
                firstLevel = static_cast<uint32_t>(m_levelData.size());
                m_levelData.push_back({item.firstIndex, item.indexCount, 0.0f, item.groups});

                for(const SectionLevel& level : item.getLevels())
                    m_levelData.push_back({level.firstIndex, level.indexCount, level.error * item.errorScale, level.groups});
            }

            previous = &item;

            const DrawBatch batch{item.geometry, item.isMasked(), item.isMirrored(), item.isDoubleSided(), item.getIndexType(), item.hasSubsurface(), item.sways()};

            if(m_batches.empty() || !m_batches.back().drawsLike(batch))
            {
                fillItemGroup();
                m_batches.push_back(batch);
                m_batches.back().firstItem = getItemCount();
            }

            const bool startsObject = m_objects[item.objectIndex].firstItem == index;
            const uint32_t flags = (startsObject ? k_startsObject : 0) | (item.isTransparent() ? k_transparent : 0) | (item.isDoubleSided() ? k_doubleSided : 0) | (item.sways() ? k_sways : 0);

            m_itemData.push_back({item.firstVertex, flags, firstLevel, item.levelCount + 1});
            m_instanceData.push_back({item.objectIndex, item.materialIndex});
            m_batches.back().triangleGroupCount += item.groups.count;
            ++m_batches.back().itemCount;
        }

        fillItemGroup();

        for(uint32_t batch = 0; batch < m_batches.size(); ++batch)
        {
            const uint32_t firstGroup = m_batches[batch].firstItem / k_itemsPerGroup;
            const uint32_t lastGroup = firstGroup + (m_batches[batch].itemCount - 1) / k_itemsPerGroup;

            for(uint32_t group = firstGroup; group <= lastGroup; ++group)
                m_itemGroups.push_back({firstGroup, batch, group == lastGroup ? 1u : 0u});
        }

        m_itemTable.markAll();
        m_levelTable.markAll();
        m_instanceTable.markAll();
        m_itemGroupTable.markAll();
    }

    void RenderScene::fillItemGroup()
    {
        const size_t count = (m_itemData.size() + k_itemsPerGroup - 1) / k_itemsPerGroup * k_itemsPerGroup;

        m_itemData.resize(count);
        m_instanceData.resize(count);
    }

    LightBlockers RenderScene::countLightBlockers(const math::Vec3& viewer, float viewDistance, const DetailLimit& detail) const
    {
        const math::AABB area{viewer - math::Vec3(viewDistance), viewer + math::Vec3(viewDistance)};
        LightBlockers blockers;

        for(size_t i = 0; i < m_objects.size(); ++i)
        {
            const math::AABB& bounds = m_bounds[i];

            if(!math::intersects(area, bounds))
                continue;

            const math::Vec3 gap = math::max(math::max(bounds.min - viewer, viewer - bounds.max), math::Vec3(0.0f));
            const float allowedError = detail.getAllowedError(math::length(gap));

            const math::Mat4& model = m_objectData[i].model;
            const float scale = std::max({math::length(math::Vec3(model[0])), math::length(math::Vec3(model[1])), math::length(math::Vec3(model[2]))});

            for(const DrawItem& item : std::span(m_items).subspan(m_objects[i].firstItem, m_objects[i].itemCount))
            {
                if(item.isTransparent())
                    continue;

                uint32_t indexCount = item.indexCount;

                for(const SectionLevel& level : item.getLevels())
                {
                    if(level.error * item.errorScale * scale > allowedError)
                        break;

                    indexCount = level.indexCount;
                }

                blockers.triangles += indexCount / 3;
                ++blockers.items;
            }
        }

        return blockers;
    }

    std::span<const math::AABB> RenderScene::findChanges()
    {
        if(m_onlyMoved)
            return m_changes;

        m_changes.clear();

        const size_t count = std::max(m_objects.size(), m_previousObjects.size());

        for(size_t i = 0; i < count; ++i)
        {
            const bool exists = i < m_objects.size();
            const bool existed = i < m_previousObjects.size();
            const bool samePlace = exists && existed && std::memcmp(&m_bounds[i], &m_previousBounds[i], sizeof(math::AABB)) == 0;

            if(samePlace && looksTheSame(i))
                continue;

            if(existed)
                m_changes.push_back(addWindReach(m_previousBounds[i], m_previousObjectData[i]));

            if(exists && !samePlace)
                m_changes.push_back(addWindReach(m_bounds[i], m_objectData[i]));
        }

        return m_changes;
    }

    bool RenderScene::looksTheSame(size_t object) const
    {
        constexpr size_t k_shownWithoutWind = offsetof(MaterialGpuData, flutter);

        const RenderObject& current = m_objects[object];
        const RenderObject& previous = m_previousObjects[object];

        if(current.mesh != previous.mesh || current.itemCount != previous.itemCount)
            return false;

        if(std::memcmp(&m_objectData[object].model, &m_previousObjectData[object].model, sizeof(math::Mat4)) != 0)
            return false;

        for(uint32_t i = 0; i < current.itemCount; ++i)
        {
            const DrawItem& item = m_items[current.firstItem + i];
            const DrawItem& previousItem = m_previousItems[previous.firstItem + i];

            if(item.isMasked() != previousItem.isMasked() || item.isTransparent() != previousItem.isTransparent())
                return false;

            if(item.levelCount != previousItem.levelCount || item.errorScale != previousItem.errorScale)
                return false;

            if(std::memcmp(&m_materials[item.materialIndex], &m_previousMaterials[previousItem.materialIndex], k_shownWithoutWind) != 0)
                return false;
        }

        return true;
    }

    std::span<const RenderObject> RenderScene::getObjects() const
    {
        return m_objects;
    }

    std::span<const RenderLight> RenderScene::getLights() const
    {
        return m_lights;
    }

    const RenderSun& RenderScene::getSun() const
    {
        return m_sun;
    }

    const std::optional<components::LightProbes>& RenderScene::getLightProbes() const
    {
        return m_lightProbes;
    }

    const std::optional<components::Fog>& RenderScene::getFog() const
    {
        return m_fog;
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
        return std::ranges::any_of(m_batches, &DrawBatch::sways);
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

    std::optional<uint32_t> RenderScene::findPlant(EntityId entity) const
    {
        const uint32_t object = entity.index < m_links.size() ? m_links[entity.index].object : k_noObject;

        if(object >= m_objects.size() || m_objects[object].entity != entity || !isPlant(m_objectData[object]))
            return std::nullopt;

        return object;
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

    std::span<const DrawBatch> RenderScene::getBatches() const
    {
        return m_batches;
    }

    uint32_t RenderScene::getItemCount() const
    {
        return static_cast<uint32_t>(m_itemData.size());
    }

    uint32_t RenderScene::getItemGroupCount() const
    {
        return static_cast<uint32_t>(m_itemGroups.size());
    }

    bool RenderScene::hasSubsurface() const
    {
        return std::ranges::any_of(m_batches, &DrawBatch::subsurface);
    }

    void RenderScene::gatherObjects(Scene& scene, const AssetStore& assets, float emissiveStrength)
    {
        static_assert(sizeof(ObjectGpuData) == 128, "ObjectGpuData must match ObjectData in mesh_data.glsl and Object in cull_data.glsl");
        static_assert(sizeof(MaterialGpuData) == 96 && offsetof(MaterialGpuData, flutter) == 80, "MaterialGpuData must match the shader MaterialData struct");

        std::swap(m_objectData, m_previousObjectData);
        std::swap(m_bounds, m_previousBounds);
        std::swap(m_objects, m_previousObjects);
        std::swap(m_items, m_previousItems);
        std::swap(m_materials, m_previousMaterials);

        m_objectData.clear();
        m_bounds.clear();
        m_objects.clear();
        m_items.clear();
        m_materials.clear();
        m_meshes.clear();
        std::fill(m_links.begin(), m_links.end(), EntityLink{});
        std::fill(m_materialSlots.begin(), m_materialSlots.end(), k_noMaterialSlot);

        MaterialGpuData& fallback = m_materials.emplace_back();
        fallback.baseColorFactor = math::Vec4(0.8f, 0.8f, 0.8f, 1.0f);
        fallback.baseColorTexture = k_noTexture;
        fallback.normalTexture = k_noTexture;
        fallback.ormTexture = k_noTexture;
        fallback.emissiveTexture = k_noTexture;

        KnownParent parent;

        scene.each<components::StaticMesh>([&](Entity entity, const components::StaticMesh& staticMesh)
        {
            m_meshes.push_back(staticMesh.mesh);
            const Mesh* mesh = assets.get(staticMesh.mesh);

            if(!mesh)
                return;

            const math::Mat4 model = getModelMatrix(entity, parent);
            const bool isMirrored = math::isMirrored(model);
            const uint32_t objectIndex = static_cast<uint32_t>(m_objectData.size());

            const math::AABB bounds = math::transform(mesh->bounds, model);

            m_bounds.push_back(bounds);
            getLink(entity.getId()).object = objectIndex;

            RenderObject& object = m_objects.emplace_back();
            object.entity = entity.getId();
            object.mesh = staticMesh.mesh;
            object.firstItem = static_cast<uint32_t>(m_items.size());

            const bool usesLevels = mesh->detail != DetailLevel::Full;
            const float errorScale = usesLevels ? 1.0f / getAllowedPixels(mesh->detail) : 1.0f;
            const bool hasShortIndices = mesh->indexType == gpu::IndexType::Uint16;
            bool isPlant = mesh->sway > 0.0f;

            for(const MeshSection& section : mesh->sections)
            {
                const Material* material = assets.get(section.material);
                const bool isMasked = material && material->alphaMode == assets::AlphaMode::Mask;
                const uint32_t materialIndex = material ? getMaterialIndex(section.material, assets, emissiveStrength) : 0;

                const bool isDoubleSided = material && material->doubleSided;
                const bool hasSubsurface = material && material->subsurface > 0.0f;
                const bool isTransparent = material && material->transparent;
                const bool flutters = material && material->flutter > 0.0f;
                const bool sways = hasWind() && (mesh->sway > 0.0f || flutters);
                const uint32_t levelCount = usesLevels ? static_cast<uint32_t>(section.levels.size()) : 0;

                const uint64_t key = makeSortKey(isMasked, isMirrored, isDoubleSided, hasShortIndices, hasSubsurface, sways, isTransparent, staticMesh.mesh.index, materialIndex);

                m_items.push_back({key, mesh->geometry.get(), section.levels.data(), levelCount, mesh->firstVertex, section.firstIndex, section.indexCount, section.groups, materialIndex, objectIndex, staticMesh.mesh.generation, errorScale});
                isPlant |= flutters;
            }

            object.itemCount = static_cast<uint32_t>(m_items.size()) - object.firstItem;
            m_objectData.push_back(makeObjectData(model, *mesh, bounds, isPlant));
        });
    }

    void RenderScene::gatherSun(Scene& scene)
    {
        m_sun = {};
        uint32_t sunCount = 0;

        scene.each<components::DirectionalLight>([&](Entity entity, const components::DirectionalLight& light)
        {
            if(sunCount++ > 0)
                return;

            m_sun.direction = math::normalize(entity.getWorldRotation() * math::Vec3(0.0f, 0.0f, 1.0f));
            m_sun.illuminance = light.color * light.illuminance;
            m_sun.castShadow = light.castShadow;
        });

        components::Sky shownSky;
        uint32_t skyCount = 0;

        scene.each<components::Sky>([&](Entity, const components::Sky& sky)
        {
            if(skyCount++ == 0)
                shownSky = sky;
        });

        m_sun.diskSize = std::clamp(shownSky.sunDiskSize, 0.05f, 20.0f);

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

    uint32_t RenderScene::getMaterialIndex(MaterialId id, const AssetStore& assets, float emissiveStrength)
    {
        if(id.index >= m_materialSlots.size())
            m_materialSlots.resize(id.index + 1, k_noMaterialSlot);

        uint32_t& slot = m_materialSlots[id.index];

        if(slot != k_noMaterialSlot)
            return slot;

        const Material* material = assets.get(id);
        const gpu::Texture* baseColor = assets.get(material->baseColor);
        const gpu::Texture* normal = assets.get(material->normal);
        const gpu::Texture* orm = assets.get(material->orm);
        const gpu::Texture* emissive = assets.get(material->emissive);

        slot = static_cast<uint32_t>(m_materials.size());

        MaterialGpuData& data = m_materials.emplace_back();
        data.baseColorFactor = material->baseColorFactor;
        data.baseColorTexture = baseColor ? baseColor->getIndex() : k_noTexture;
        data.normalTexture = normal ? normal->getIndex() : k_noTexture;
        data.ormTexture = orm ? orm->getIndex() : k_noTexture;
        data.alphaCutoff = material->alphaCutoff;
        data.metallic = material->metallic;
        data.roughness = material->roughness;
        data.occlusionStrength = material->occlusionStrength;
        data.doubleSided = material->doubleSided ? 1 : 0;
        data.emissive = material->emissiveColor * (material->emissiveLuminance * emissiveStrength);
        data.emissiveTexture = emissive ? emissive->getIndex() : k_noTexture;
        data.subsurfaceColor = material->subsurfaceColor;
        data.subsurface = material->subsurface;
        data.flutter = material->flutter;

        return slot;
    }
} //namespace vlx::engine
