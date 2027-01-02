#ifndef VLX_ENGINE_DRAW_ITEMS_HPP
#define VLX_ENGINE_DRAW_ITEMS_HPP

#include "mesh_gpu_data.hpp"

#include "engine/asset_store.hpp"
#include "engine/geometry_buffer.hpp"
#include "engine/scene_programs.hpp"

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/math/aabb.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    struct DrawItem
    {
        uint64_t sortKey{0};
        const GeometryBuffer* geometry{nullptr};
        const SectionLevel* levels{nullptr};
        const math::AABB* ownBounds{nullptr};
        uint32_t levelCount{0};
        uint32_t firstVertex{0};
        uint32_t firstIndex{0};
        uint32_t indexCount{0};
        assets::GroupRange groups;
        uint32_t materialIndex{0};
        uint32_t objectIndex{0};
        MeshId mesh;
        uint32_t section{0};
        float errorScale{1.0f};
        float textureDensity{0.0f};
        ProgramId program;

        std::span<const SectionLevel> getLevels() const { return {levels, levelCount}; }
        SectionLevel chooseLevel(float scale, float allowedError) const;
        bool isMasked() const { return (sortKey >> 63) != 0; }
        bool isMirrored() const { return ((sortKey >> 62) & 1) != 0; }
        bool isDoubleSided() const { return ((sortKey >> 61) & 1) != 0; }
        gpu::IndexType getIndexType() const { return ((sortKey >> 60) & 1) != 0 ? gpu::IndexType::Uint16 : gpu::IndexType::Uint32; }
        bool hasSubsurface() const { return ((sortKey >> 59) & 1) != 0; }
        bool sways() const { return ((sortKey >> 58) & 1) != 0; }
        bool isTranslucent() const { return ((sortKey >> 57) & 1) != 0; }
        bool isGround() const { return ((sortKey >> 56) & 1) != 0; }

        bool operator==(const DrawItem&) const = default;
    };

    struct DrawBatch
    {
        const GeometryBuffer* geometry{nullptr};
        bool masked{false};
        bool mirrored{false};
        bool doubleSided{false};
        gpu::IndexType indexType{gpu::IndexType::Uint32};
        bool subsurface{false};
        bool sways{false};
        bool ground{false};
        ProgramId program;
        uint32_t firstItem{0};
        uint32_t itemCount{0};
        uint64_t triangleGroupCount{0};

        const GeometryBuffer* findGeometry() const;

        bool drawsLike(const DrawBatch& other) const
        {
            return geometry == other.geometry && masked == other.masked && mirrored == other.mirrored && doubleSided == other.doubleSided && indexType == other.indexType && subsurface == other.subsurface && sways == other.sways && ground == other.ground && program == other.program;
        }
    };

    class DrawItems
    {
    public:
        static constexpr uint32_t k_itemsPerGroup = 64;
        static constexpr uint32_t k_noBounds = UINT32_MAX;

        struct Item
        {
            uint32_t firstVertex{0};
            uint32_t flags{0};
            uint32_t firstLevel{0};
            uint32_t levelCount{0};
            uint32_t ownBounds{k_noBounds};
        };

        struct Level
        {
            uint32_t firstIndex{0};
            uint32_t indexCount{0};
            float error{0.0f};
            assets::GroupRange groups;
        };

        struct Group
        {
            uint32_t firstGroup{0};
            uint32_t batch{0};
            uint32_t endsBatch{0};
        };

        struct Changes
        {
            bool everything{false};
            size_t firstNewLevel{0};
            size_t firstNewBounds{0};
            std::vector<uint32_t> slots;
        };

        void rebuild(std::span<const DrawItem> items);
        void add(std::span<const DrawItem> items, std::span<const uint32_t> added);
        void remove(std::span<const DrawItem> items, uint32_t removed);
        bool isWasteful() const;
        uint32_t getSlot(uint32_t item) const;

        std::span<const DrawBatch> getBatches() const;
        std::span<const Item> getItems() const;
        std::span<const Level> getLevels() const;
        std::span<const math::AABB> getOwnBounds() const;
        std::span<const InstanceGpuData> getInstances() const;
        std::span<const Group> getGroups() const;

        const Changes& getChanges() const;
        void forgetChanges();

    private:
        struct Room
        {
            uint32_t size{0};
            uint32_t used{0};
            uint32_t wanted{0};
            std::vector<uint32_t> free;

            uint32_t getFreeCount() const { return size - used + static_cast<uint32_t>(free.size()); }
        };

        struct Place
        {
            uint32_t batch{0};
            uint32_t slot{0};
        };

        struct SectionKey
        {
            MeshId mesh;
            uint32_t section{0};

            bool operator==(const SectionKey&) const = default;
        };

        struct SectionHash
        {
            size_t operator()(const SectionKey& key) const { return std::hash<uint64_t>{}((uint64_t(key.mesh.index) << 32 | key.mesh.generation) * 31 + key.section); }
        };

        struct SectionPlace
        {
            uint32_t firstLevel{0};
            uint32_t ownBounds{k_noBounds};
        };

        static DrawBatch makeBatch(const DrawItem& item);
        static uint32_t roundToGroups(uint32_t itemCount);

        uint32_t findBatch(const DrawItem& item);
        SectionPlace findSection(const DrawItem& item);
        void makeRoom();
        void makeGroups();
        void write(const DrawItem& item, const Place& place);

        std::vector<DrawBatch> m_batches;
        std::vector<Room> m_rooms;
        std::vector<Place> m_places;
        std::vector<Item> m_items;
        std::vector<Level> m_levels;
        size_t m_neededLevels{0};
        std::vector<math::AABB> m_ownBounds;
        std::vector<InstanceGpuData> m_instances;
        std::vector<Group> m_groups;
        std::unordered_map<SectionKey, SectionPlace, SectionHash> m_sections;
        SectionKey m_lastSection;
        SectionPlace m_lastPlace;
        std::vector<uint32_t> m_order;
        Changes m_changes;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_DRAW_ITEMS_HPP
