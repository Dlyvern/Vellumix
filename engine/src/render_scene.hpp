#ifndef VLX_ENGINE_RENDER_SCENE_HPP
#define VLX_ENGINE_RENDER_SCENE_HPP

#include "arrived_cells.hpp"
#include "box_values.hpp"
#include "detail_limit.hpp"
#include "draw_items.hpp"
#include "draw_list.hpp"
#include "light_clusters.hpp"
#include "look_pipelines.hpp"
#include "material_look.hpp"
#include "mesh_gpu_data.hpp"
#include "plant_leans.hpp"
#include "render_decal.hpp"
#include "scene_table.hpp"
#include "texture_viewer.hpp"
#include "translucent_draw.hpp"
#include "world_look.hpp"

#include "engine/asset_store.hpp"
#include "engine/components/fog.hpp"
#include "engine/components/light_probes.hpp"
#include "engine/components/own_materials.hpp"
#include "engine/components/sky.hpp"
#include "engine/components/static_mesh.hpp"
#include "engine/components/terrain.hpp"
#include "engine/material_clock.hpp"
#include "engine/placed_meshes.hpp"
#include "engine/scene.hpp"
#include "engine/texture_needs.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/math/aabb.hpp"
#include "vellumix/math/frustum.hpp"
#include "vellumix/math/math.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    struct RenderObject
    {
        EntityId entity;
        PlacedId placed;
        MeshId mesh;
        uint32_t firstItem{0};
        uint32_t itemCount{0};
        std::optional<CellPlace> cell;
        bool isGround{false};
        uint32_t steepMaterial{GroundGpuData::k_noMaterial};
        float steepAngle{0.0f};

        bool hasSteepMaterial() const { return steepMaterial != GroundGpuData::k_noMaterial; }
        bool isPlaced() const { return placed.valid(); }
        bool exists() const { return entity.valid() || isPlaced(); }
        bool shows(const RenderObject& other) const { return entity == other.entity && placed == other.placed && mesh == other.mesh; }
    };

    struct LightBlockers
    {
        uint64_t items{0};
        uint64_t triangles{0};
    };

    struct RenderSun
    {
        math::Vec3 direction{0.0f, 1.0f, 0.0f};
        math::Vec3 illuminance{0.0f};
        float diskSize{0.0f};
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
        struct Changes
        {
            std::span<const math::AABB> objects;
            std::span<const math::AABB> streamed;
            std::span<const math::AABB> textures;
        };

        RenderScene(gpu::Device& device, LookPipelines& looks);

        void advance(float seconds);
        void prepareLooks(Scene& scene, const AssetStore& assets);
        bool prepareMesh(MeshId mesh, Scene* scene, const AssetStore& assets);
        bool prepareMaterial(MaterialId material, Scene* scene, const AssetStore& assets);
        void gather(Scene& scene, const AssetStore& assets, PlacedMeshes* placed, float emissiveStrength);
        bool isHoldingBack() const;
        bool upload(gpu::CommandList& commands, PlantLeans& plantLeans);

        Changes findChanges();
        const std::optional<math::AABB>& findSceneBounds();
        WorldLook makeLook(const AssetStore& assets) const;
        WorldLook::Cells makeNewLooks(const AssetStore& assets) const;
        const WorldLook::Cells& getLeftLooks() const;
        void updateCells(Scene& scene);
        bool hasAllCells() const;
        const PresentCells* getPresentCells() const;
        const ArrivedCells& getArrivedCells() const;
        void findTextureNeeds(const TextureViewer& viewer, TextureNeeds& needs);
        LightBlockers countLightBlockers(const math::Vec3& viewer, float viewDistance, const DetailLimit& detail) const;
        void findTranslucent(const math::Frustum& frustum, const DetailLimit& detail, std::vector<TranslucentDraw>& draws) const;
        bool hasTranslucent() const;

        uint32_t getObjectCount() const;
        std::span<const RenderLight> getLights() const;
        std::span<const RenderDecal> getDecals() const;
        const RenderSun& getSun() const;
        const components::Sky& getSky() const;
        const std::optional<components::LightProbes>& getLightProbes() const;
        const std::optional<components::Fog>& getFog() const;
        const GroundGpuData& getGround() const;

        std::span<const DrawBatch> getBatches() const;
        uint32_t getItemCount() const;
        uint32_t getItemGroupCount() const;
        bool hasSubsurface() const;

        bool hasMovedObjects() const;
        uint32_t getTrackedObjectCount() const;
        bool hasSwayingObjects() const;

        bool hasWind() const;
        uint64_t getWindRevision() const;
        uint64_t getPlantRevision() const;
        bool hasPlants(const math::Frustum& area) const;
        bool hasMovingHoles() const;
        bool hasMovingHoles(const math::Frustum& area) const;
        std::optional<uint32_t> findObject(EntityId entity) const;
        std::optional<uint32_t> findPlant(EntityId entity) const;
        std::optional<uint32_t> findMaterialIndex(MaterialId material) const;
        math::AABB getMovingBounds(uint32_t object) const;

        uint64_t getObjectsAddress() const;
        uint64_t getPreviousObjectsAddress() const;
        uint64_t getMaterialsAddress() const;
        uint64_t getBoxValuesAddress() const;
        float getMaterialTime() const;
        uint64_t getBoundsAddress() const;
        uint64_t getItemsAddress() const;
        uint64_t getLevelsAddress() const;
        uint64_t getOwnBoundsAddress() const;
        uint64_t getInstancesAddress() const;
        uint64_t getItemGroupsAddress() const;
        uint64_t getWindAddress() const;
        MeshPushConstants makePushConstants(const math::Mat4& viewProjection, uint64_t sceneData) const;

    private:
        static constexpr uint32_t k_noObject = UINT32_MAX;
        static constexpr uint32_t k_allObjects = UINT32_MAX;
        static constexpr size_t k_checksPerFrame = 1024;

        struct WindState
        {
            math::Vec2 velocity{0.0f};
            math::Vec2 gustOffset{0.0f};
            float time{0.0f};
            float gusts{0.0f};
            std::array<float, 2> padding{};

            bool operator==(const WindState&) const = default;
        };

        struct WindGpuData
        {
            WindState now;
            WindState before;
            uint64_t leans{0};
            uint64_t padding{0};
        };

        struct GatheredFrom
        {
            const Scene* scene{nullptr};
            const PlacedMeshes* placed{nullptr};
            uint64_t meshRevision{0};
            float emissiveStrength{0.0f};
            bool hasWind{false};

            bool operator==(const GatheredFrom&) const = default;
        };

        struct MaterialKind
        {
            bool masked{false};
            bool doubleSided{false};
            bool subsurface{false};
            bool translucent{false};
            bool flutters{false};

            bool operator==(const MaterialKind&) const = default;
        };

        struct KnownMaterial
        {
            MaterialId id;
            MaterialKind kind;
            MaterialLook look;
            ProgramId program;
            bool hasRoughnessBox{false};
            bool hasMovingHoles{false};
            BoxValues::Range boxValues;
        };

        struct NewMaterial
        {
            uint32_t slot{0};
            KnownMaterial known;
            MaterialGpuData data;
            std::vector<BoxValueGpuData> boxValues;
        };

        struct MaterialChange
        {
            bool kind{false};
            bool look{false};
            bool textures{false};
            bool program{false};
        };

        struct KnownParent
        {
            EntityId entity;
            math::Mat4 world{1.0f};
        };

        struct EntityLink
        {
            EntityId entity;
            MeshId mesh;
            uint32_t object{k_noObject};
            bool isMoved{false};
            bool isOutdated{false};
            bool isWaiting{false};
            bool isHidden{false};
        };

        struct PlacedLink
        {
            PlacedId id;
            uint32_t object{k_noObject};
            bool isOutdated{false};
            bool isWaiting{false};
        };

        struct Source
        {
            RenderObject object;
            math::Mat4 model{1.0f};
            const components::OwnMaterials* ownMaterials{nullptr};
            const components::Terrain* terrain{nullptr};
            bool receivesDecals{true};
            bool canSway{true};
        };

        static math::Mat4 getModelMatrix(Entity entity, KnownParent& parent);
        static ObjectGpuData makeObjectData(const math::Mat4& model, const Mesh& mesh, const math::AABB& bounds, bool isPlant, bool receivesDecals);

        static bool isPlant(const ObjectGpuData& data);
        static bool isSamePlant(const ObjectGpuData& a, const ObjectGpuData& b);
        static math::AABB addWindReach(const math::AABB& bounds, const ObjectGpuData& data);

        void updateWind(Scene& scene);
        bool uploadWind(gpu::CommandList& commands, PlantLeans& plantLeans);

        bool updateObjects(Scene& scene, const AssetStore& assets);
        void findOutdatedObjects(Scene& scene);
        void findReadyObjects(Scene& scene);
        void findNewMeshes(Scene& scene);
        void findNewMaterials(const AssetStore& assets);
        void applyNewMaterials();
        void markOutdated(EntityId entity);
        void markOutdated(PlacedId placed);
        void findOutdatedPlaced(const AssetStore& assets);
        void findMovedObjects(Scene& scene);
        void moveObject(Entity entity, uint32_t object, const AssetStore& assets, KnownParent& parent);
        void remakeObject(Entity entity, const AssetStore& assets, KnownParent& parent);
        void remakePlaced(PlacedId id, const AssetStore& assets);
        void fillItems(const Source& source, const Mesh& mesh, uint32_t object, const AssetStore& assets);
        void regroupObject(uint32_t object);
        void removeObject(uint32_t object);
        void removeItems(uint32_t object);
        void removeLastHoles();
        void markObject(uint32_t object);
        void addChange(const RenderObject& object, const math::AABB& bounds);
        bool isStreamed(const RenderObject& object) const;
        void checkTransforms(Scene& scene);
        EntityLink& getLink(EntityId entity);
        PlacedLink& getLink(PlacedId placed);
        uint32_t& getNumber(const RenderObject& object);

        void gatherObjects(Scene& scene, const AssetStore& assets);
        void placeObjects(Scene& scene, const AssetStore& assets);
        void findOutdatedData();
        void trackObjects();
        uint32_t findPreviousObject(const RenderObject& object) const;
        uint32_t findCurrentObject(const RenderObject& object) const;

        static MeshLook makeMeshLook(const Mesh& mesh, const MaterialKind& kind, ProgramId program, bool hasWind);
        bool prepareMesh(const Mesh& mesh, const components::OwnMaterials* ownMaterials, bool sways, const AssetStore& assets);
        bool willSway(Scene& scene);
        const components::OwnMaterials* findOwnMaterials(Entity entity) const;
        Source makeSource(Entity entity, MeshId mesh, KnownParent& parent) const;
        static Source makeSource(PlacedId id, const PlacedMesh& placed);
        bool isReadyToShow(const Mesh& mesh, const components::OwnMaterials* ownMaterials, bool canSway, const AssetStore& assets);
        ProgramId chooseProgram(const RenderObject& object, const MeshLook& look, MaterialId material);
        void waitForLook(const RenderObject& object);

        uint32_t takeObject();
        uint32_t takeItems(uint32_t count);
        void fillObject(const Source& source, const Mesh& mesh, uint32_t firstItem, const AssetStore& assets);

        void markItems();
        bool uploadItems(gpu::CommandList& commands);

        static float getSteepAngle(const components::Terrain& terrain);
        void findSteepMaterial(const Source& source, uint32_t object, const AssetStore& assets);
        void gatherGround(Scene& scene);
        void gatherSun(Scene& scene);
        void gatherLights(Scene& scene);
        void gatherDecals(Scene& scene, const AssetStore& assets);
        void markNewMaterials(size_t firstNew);
        void addDecalNeeds(const TextureViewer& viewer, TextureNeeds& needs) const;
        template<typename Component>
        static std::optional<Component> findFirst(Scene& scene, const char* name, bool& warnedExtra);

        static MaterialKind getKind(const Material& material, const SceneProgram* program);
        static ProgramId findProgram(const Material& material, const AssetStore& assets);
        static MaterialId findMaterial(const MeshSection& section, const components::OwnMaterials* ownMaterials, const AssetStore& assets);
        uint32_t getMaterialIndex(MaterialId id, const AssetStore& assets);
        NewMaterial makeMaterial(uint32_t slot, MaterialId materialId, const AssetStore& assets) const;
        void setMaterial(const NewMaterial& material);
        static MaterialLook makeMaterialLook(const Material& material, const SceneProgram* program, const MaterialGpuData& data, const AssetStore& assets);

        bool looksTheSame(size_t object, size_t previous) const;
        bool usesSameTextures(size_t object, size_t previous) const;
        WorldLook::Cells makeLooks(const std::set<CellPlace>& cells, const AssetStore& assets) const;
        std::optional<SceneLook::Object> makeObjectLook(size_t object, const AssetStore& assets) const;
        static std::set<CellPlace> findCells(Scene& scene, std::span<const EntityId> entities);
        float getScale(size_t object) const;

        LookPipelines& m_looks;
        uint64_t m_lookRevision{0};
        std::vector<EntityId> m_waitingEntities;
        std::vector<PlacedId> m_waitingPlaced;
        bool m_hasHiddenObjects{false};
        GatheredFrom m_gatheredFrom;
        uint64_t m_assetRevision{0};
        uint64_t m_swapRevision{0};
        uint64_t m_sourceRevision{0};
        bool m_onlyUpdated{false};
        Scene::Changes m_sceneChanges;
        std::unordered_map<uint32_t, components::OwnMaterials> m_ownMaterials;
        std::vector<EntityId> m_knownEntities;
        std::vector<components::StaticMesh> m_knownMeshes;
        std::vector<EntityLink> m_links;
        std::vector<EntityLink> m_previousLinks;
        PlacedMeshes* m_placed{nullptr};
        uint64_t m_placedRevision{0};
        std::vector<PlacedLink> m_placedLinks;
        std::vector<PlacedLink> m_previousPlacedLinks;
        std::vector<Entity> m_movedFamily;
        std::vector<uint32_t> m_movedObjects;
        std::vector<uint32_t> m_removedObjects;
        std::vector<EntityId> m_outdatedEntities;
        std::vector<PlacedId> m_outdatedPlaced;
        std::vector<RenderObject> m_shownObjects;
        std::vector<uint32_t> m_newItems;
        std::vector<uint32_t> m_freeObjects;
        std::unordered_map<uint32_t, std::vector<uint32_t>> m_freeItems;
        uint32_t m_objectCount{0};
        const PresentCells* m_presentCells{nullptr};
        ArrivedCells m_arrivedCells;
        WorldLook::Cells m_leftLooks;
        uint64_t m_cellRevision{0};
        uint64_t m_cellAssignment{0};
        size_t m_nextCheck{0};
        size_t m_nextNeed{0};

        std::vector<ObjectGpuData> m_objectData;
        std::vector<math::AABB> m_bounds;
        std::optional<math::AABB> m_sceneBounds;
        bool m_hasNewBounds{true};
        std::vector<RenderObject> m_objects;
        std::vector<DrawItem> m_items;
        std::vector<uint32_t> m_translucentItems;
        std::vector<MaterialGpuData> m_materials;
        std::vector<KnownMaterial> m_knownMaterials;
        std::vector<uint32_t> m_materialSlots;
        std::vector<uint32_t> m_freeMaterials;
        std::vector<NewMaterial> m_newMaterials;
        std::vector<MaterialChange> m_materialChanges;
        std::vector<uint32_t> m_changedObjects;
        std::vector<uint32_t> m_retexturedObjects;
        std::vector<uint32_t> m_regroupedObjects;
        BoxValues m_boxValues;
        std::vector<ObjectGpuData> m_previousObjectData;
        std::vector<math::AABB> m_previousBounds;
        std::vector<RenderObject> m_previousObjects;
        std::vector<DrawItem> m_previousItems;
        std::vector<MaterialGpuData> m_previousMaterials;
        std::vector<KnownMaterial> m_previousKnownMaterials;
        BoxValues m_previousBoxValues;
        DrawItems m_drawItems;
        SceneTable m_objectTable;
        SceneTable m_materialTable;
        SceneTable m_boxValueTable;
        SceneTable m_boundsTable;
        SceneTable m_itemTable;
        SceneTable m_levelTable;
        SceneTable m_ownBoundsTable;
        SceneTable m_instanceTable;
        SceneTable m_itemGroupTable;
        std::vector<math::AABB> m_changes;
        std::vector<math::AABB> m_streamedChanges;
        std::vector<math::AABB> m_textureChanges;
        std::vector<RenderLight> m_lights;
        std::vector<RenderDecal> m_decals;
        RenderSun m_sun;
        components::Sky m_sky;
        std::optional<components::LightProbes> m_lightProbes;
        std::optional<components::Fog> m_fog;
        GroundGpuData m_ground;
        WindGpuData m_wind;
        float m_windTime{0.0f};
        MaterialClock m_materialClock;
        math::Vec2 m_gustOffset{0.0f};
        uint64_t m_windRevision{0};
        uint64_t m_plantRevision{0};
        uint32_t m_trackedObjects{0};
        uint64_t m_objectsAddress{0};
        uint64_t m_previousObjectsAddress{0};
        uint64_t m_materialsAddress{0};
        uint64_t m_boxValuesAddress{0};
        uint64_t m_boundsAddress{0};
        uint64_t m_itemsAddress{0};
        uint64_t m_levelsAddress{0};
        uint64_t m_ownBoundsAddress{0};
        uint64_t m_instancesAddress{0};
        uint64_t m_itemGroupsAddress{0};
        uint64_t m_windAddress{0};
        bool m_warnedExtraSuns{false};
        bool m_warnedExtraLightProbes{false};
        bool m_warnedExtraFogs{false};
        bool m_warnedExtraWinds{false};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_RENDER_SCENE_HPP
