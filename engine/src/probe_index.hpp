#ifndef VLX_ENGINE_PROBE_INDEX_HPP
#define VLX_ENGINE_PROBE_INDEX_HPP

#include "probe_block.hpp"
#include "world_look.hpp"

#include "vellumix/math/aabb.hpp"

#include <cstdint>
#include <unordered_map>

namespace vlx::engine
{
    class ProbeIndex
    {
    public:
        struct Block
        {
            ProbePlaces photos;
            ProbePlaces lights;
            uint64_t photoBytes{0};
            uint64_t lightBytes{0};
        };

        using Blocks = std::unordered_map<ProbeBlock, Block, ProbeBlockHash>;

        ProbeIndex() = default;
        ProbeIndex(const ProbeKind& kind, WorldLook scene);

        void set(const ProbeBlock& block, const Block& content);
        void setScene(WorldLook scene);
        void forget(const math::AABB& area);

        bool contains(const ProbeCell& cell) const;
        const Block* find(const ProbeBlock& block) const;
        const Blocks& getBlocks() const;

        const ProbeKind& getKind() const;
        const WorldLook& getScene() const;
        uint32_t getPhotoCount() const;
        uint64_t getBytes() const;
        uint64_t getRevision() const;

    private:
        void count(const Block& content, bool isAdded);

        ProbeKind m_kind;
        WorldLook m_scene;
        Blocks m_blocks;
        uint32_t m_photoCount{0};
        uint64_t m_bytes{0};
        uint64_t m_revision{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_INDEX_HPP
