#ifndef VLX_ENGINE_RENDER_SCENE_HPP
#define VLX_ENGINE_RENDER_SCENE_HPP

#include "detail_limit.hpp"
#include "light_clusters.hpp"
#include "scene_table.hpp"

#include "engine/asset_store.hpp"
#include "engine/components/light_probes.hpp"
#include "engine/scene.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace vlx::engine
{
    struct DrawItem
    {
        uint64_t sortKey{0};
        const GeometryBuffer* geometry{nullptr};
        const SectionLevel* levels{nullptr};
        uint32_t levelCount{0};
        uint32_t firstVertex{0};
        uint32_t firstIndex{0};
        uint32_t indexCount{0};
        assets::GroupRange groups;
        uint32_t materialIndex{0};
        uint32_t objectIndex{0};
        uint32_t meshGeneration{0};
        float errorScale{1.0f};

        std::span<const SectionLevel> getLevels() const { return {levels, levelCount}; }
        bool isMasked() const { return (sortKey >> 63) != 0; }
        bool isMirrored() const { return ((sortKey >> 62) & 1) != 0; }
        bool isDoubleSided() const { return ((sortKey >> 61) & 1) != 0; }
        bool isTransparent() const { return ((sortKey >> 60) & 1) != 0; }

        bool operator==(const DrawItem&) const = default;
    };

    struct DrawBatch
    {
        const GeometryBuffer* geometry{nullptr};
        bool masked{false};
        bool mirrored{false};
        bool doubleSided{false};
        uint32_t firstItem{0};
        uint32_t itemCount{0};
        uint64_t triangleGroupCount{0};

        bool drawsLike(const DrawBatch& other) const
        {
            return geometry == other.geometry && masked == other.masked && mirrored == other.mirrored && doubleSided == other.doubleSided;
        }
    };

    struct RenderObject
    {
        EntityId entity;
        MeshId mesh;
        uint32_t firstItem{0};
        uint32_t itemCount{0};
    };

    struct RenderSun
    {
        math::Vec3 direction{0.0f, 1.0f, 0.0f};
        math::Vec3 illuminance{0.0f};
        bool castShadow{false};
    };

    enum class LightType
    {
        Point,
        Spot
    };

    struct RenderLight
    {
        EntityId entity;
        LightType type{LightType::Point};
        math::Vec3 position{0.0f};
        math::Vec3 direction{0.0f, 0.0f, -1.0f};
        math::Vec3 intensity{0.0f};
        float range{0.0f};
        float innerAngle{0.0f};
        float outerAngle{0.0f};
        bool castShadow{false};
        bool nearProbes{false};
        LightBounds bounds;
    };

    class RenderScene
    {
    public:
        static constexpr uint32_t k_itemsPerGroup = 64;

        explicit RenderScene(gpu::Device& device);

        void gather(Scene& scene, const AssetStore& assets, float emissiveStrength);
        bool upload(gpu::CommandList& commands);

        std::span<const math::AABB> findChanges();
        uint64_t countLightBlockerTriangles(const math::AABB& viewers, float viewDistance, const DetailLimit& detail) const;

        std::span<const RenderObject> getObjects() const;
        std::span<const RenderLight> getLights() const;
        const RenderSun& getSun() const;
        const std::optional<components::LightProbes>& getLightProbes() const;

        std::span<const DrawBatch> getBatches() const;
        uint32_t getItemCount() const;
        uint32_t getItemGroupCount() const;

        bool hasMovedObjects() const;
        uint32_t getTrackedObjectCount() const;

        uint64_t getObjectsAddress() const;
        uint64_t getPreviousObjectsAddress() const;
        uint64_t getMaterialsAddress() const;
        uint64_t getBoundsAddress() const;
        uint64_t getItemsAddress() const;
        uint64_t getLevelsAddress() const;
        uint64_t getInstancesAddress() const;
        uint64_t getItemGroupsAddress() const;

    private:
        static constexpr uint32_t k_noObject = UINT32_MAX;
        static constexpr size_t k_checksPerFrame = 1024;

        struct ObjectGpuData
        {
            math::Mat4 model;
            math::Vec4 normalMatrix[3];
        };

        struct MaterialGpuData
        {
            math::Vec4 baseColorFactor{1.0f};
            uint32_t baseColorTexture{0};
            uint32_t normalTexture{0};
            uint32_t ormTexture{0};
            float alphaCutoff{0.5f};
            float metallic{0.0f};
            float roughness{0.5f};
            float occlusionStrength{1.0f};
            uint32_t doubleSided{0};
            math::Vec3 emissive{0.0f};
            uint32_t emissiveTexture{0};
        };

        struct ItemGpuData
        {
            uint32_t firstVertex{0};
            uint32_t flags{0};
            uint32_t firstLevel{0};
            uint32_t levelCount{0};
        };

        struct LevelGpuData
        {
            uint32_t firstIndex{0};
            uint32_t indexCount{0};
            float error{0.0f};
            assets::GroupRange groups;
        };

        struct InstanceGpuData
        {
            uint32_t objectIndex{0};
            uint32_t materialIndex{0};
        };

        struct ItemGroupGpuData
        {
            uint32_t firstGroup{0};
            uint32_t batch{0};
            uint32_t endsBatch{0};
        };

        struct GatheredFrom
        {
            const Scene* scene{nullptr};
            uint64_t sceneRevision{0};
            uint64_t assetRevision{0};
            float emissiveStrength{0.0f};

            bool operator==(const GatheredFrom&) const = default;
        };

        struct KnownParent
        {
            EntityId entity;
            math::Mat4 world{1.0f};
        };

        struct EntityLink
        {
            uint32_t object{k_noObject};
            bool isMoved{false};
        };

        struct MovedObject
        {
            uint32_t object{0};
            math::Mat4 model{1.0f};
        };

        static math::Mat4 getModelMatrix(Entity entity, KnownParent& parent);
        static ObjectGpuData makeObjectData(const math::Mat4& model);

        bool hasSameMeshes(Scene& scene) const;
        bool updateMovedObjects(Scene& scene, const AssetStore& assets);
        void findMovedObjects(Scene& scene);
        void checkTransforms(Scene& scene);
        EntityLink& getLink(EntityId entity);

        void sortItems();
        void fillItemGroup();
        void findOutdatedData();
        uint32_t countTrackedObjects() const;
        bool uploadItems(gpu::CommandList& commands);

        void gatherObjects(Scene& scene, const AssetStore& assets, float emissiveStrength);
        void gatherSun(Scene& scene);
        void gatherLights(Scene& scene);
        void gatherLightProbes(Scene& scene);
        uint32_t getMaterialIndex(MaterialId id, const AssetStore& assets, float emissiveStrength);

        bool looksTheSame(size_t object) const;

        GatheredFrom m_gatheredFrom;
        bool m_onlyMoved{false};
        std::vector<MeshId> m_meshes;
        std::vector<EntityLink> m_links;
        std::vector<EntityId> m_movedEntities;
        std::vector<Entity> m_movedFamily;
        std::vector<MovedObject> m_movedObjects;
        size_t m_nextCheck{0};

        std::vector<ObjectGpuData> m_objectData;
        std::vector<math::AABB> m_bounds;
        std::vector<RenderObject> m_objects;
        std::vector<DrawItem> m_items;
        std::vector<MaterialGpuData> m_materials;
        std::vector<uint32_t> m_materialSlots;
        std::vector<ObjectGpuData> m_previousObjectData;
        std::vector<math::AABB> m_previousBounds;
        std::vector<RenderObject> m_previousObjects;
        std::vector<DrawItem> m_previousItems;
        std::vector<MaterialGpuData> m_previousMaterials;
        std::vector<uint32_t> m_drawOrder;
        std::vector<ItemGpuData> m_itemData;
        std::vector<LevelGpuData> m_levelData;
        std::vector<InstanceGpuData> m_instanceData;
        std::vector<ItemGroupGpuData> m_itemGroups;
        std::vector<DrawBatch> m_batches;
        SceneTable m_objectTable;
        SceneTable m_materialTable;
        SceneTable m_boundsTable;
        SceneTable m_itemTable;
        SceneTable m_levelTable;
        SceneTable m_instanceTable;
        SceneTable m_itemGroupTable;
        std::vector<math::AABB> m_changes;
        std::vector<RenderLight> m_lights;
        RenderSun m_sun;
        std::optional<components::LightProbes> m_lightProbes;
        uint32_t m_trackedObjects{0};
        uint64_t m_objectsAddress{0};
        uint64_t m_previousObjectsAddress{0};
        uint64_t m_materialsAddress{0};
        uint64_t m_boundsAddress{0};
        uint64_t m_itemsAddress{0};
        uint64_t m_levelsAddress{0};
        uint64_t m_instancesAddress{0};
        uint64_t m_itemGroupsAddress{0};
        bool m_warnedExtraSuns{false};
        bool m_warnedExtraLightProbes{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_RENDER_SCENE_HPP
