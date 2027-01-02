#ifndef VLX_ENGINE_PROBE_CACHE_HPP
#define VLX_ENGINE_PROBE_CACHE_HPP

#include "probe_block.hpp"
#include "probe_light.hpp"

#include "vellumix/math/aabb.hpp"
#include "vellumix/math/math.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <unordered_map>
#include <vector>

namespace vlx::engine
{
    class ProbeCache
    {
    public:
        struct Pictures
        {
            ProbeCell cell;
            math::Vec3 position{0.0f};
            double lookTime{0.0};
            std::shared_ptr<const std::vector<uint32_t>> words;
            std::shared_ptr<const ProbeLight> light;
        };

        static constexpr uint64_t k_emptyBlockBytes = ProbeBlock::k_placeCount * sizeof(Pictures);

        struct Changes
        {
            ProbeBlock block;
            std::vector<Pictures> places;

            uint64_t getBytes() const;
        };

        static uint64_t getBytes(size_t wordCount);

        void setLimit(uint64_t bytes);
        void clear();

        void add(const ProbeBlock& block, std::vector<Pictures> places, double time);
        void store(const ProbeCell& cell, const math::Vec3& position, double lookTime, double useTime, std::span<const uint32_t> words);
        void storeLight(const ProbeCell& cell, const math::Vec3& position, const ProbeLight& light, double time, bool isPhotoSaved);
        std::vector<Pictures> forget(const math::AABB& area, float fineSpacing);
        bool makeRoom(uint64_t bytes, double usedBefore, bool losesNew);

        const Pictures* use(const ProbeCell& cell, double time);
        void use(const ProbeBlock& block, double time);
        const Pictures* find(const ProbeCell& cell) const;
        bool contains(const ProbeCell& cell) const;
        ProbePlaces getPhotos(const ProbeBlock& block) const;

        std::vector<ProbeBlock> findChanged(double changedBefore) const;
        Changes startWriting(const ProbeBlock& block, const ProbeLighting& lighting);
        void finishWriting(const Changes& changes, bool isSaved);

        uint32_t getCount() const;
        uint64_t getLimit() const;
        uint64_t getMemoryBytes() const;
        uint64_t getMemoryBytes(const ProbeBlock& block) const;
        uint64_t getNewBytes() const;

    private:
        struct Block
        {
            std::vector<Pictures> places;
            ProbePlaces photos;
            ProbePlaces newPhotos;
            ProbePlaces newLights;
            double useTime{0.0};
            double changeTime{0.0};
            uint64_t bytes{0};
            uint32_t writes{0};

            bool isNew() const;
        };

        using Blocks = std::unordered_map<ProbeBlock, Block, ProbeBlockHash>;

        static uint64_t getBytes(const Pictures& pictures);
        Block& getBlock(const ProbeBlock& block);
        Pictures change(Block& block, uint32_t index, Pictures pictures);
        void remove(Blocks::iterator block);

        Blocks m_blocks;
        uint32_t m_photoCount{0};
        uint64_t m_memoryBytes{0};
        uint64_t m_limit{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_CACHE_HPP
