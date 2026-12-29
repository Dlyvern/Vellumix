#include "probe_index.hpp"

#include <utility>

namespace vlx::engine
{
    ProbeIndex::ProbeIndex(const ProbeKind& kind, SceneLook scene) : m_kind(kind), m_scene(std::move(scene))
    {

    }

    void ProbeIndex::set(const ProbeBlock& block, const Block& content)
    {
        ++m_revision;

        const auto found = m_blocks.find(block);

        if(found != m_blocks.end())
            count(found->second, false);

        if(content.photos.none())
        {
            m_blocks.erase(block);
            return;
        }

        m_blocks.insert_or_assign(block, content);
        count(content, true);
    }

    void ProbeIndex::setScene(SceneLook scene)
    {
        if(m_scene == scene)
            return;

        m_scene = std::move(scene);
        ++m_revision;
    }

    void ProbeIndex::forget(const math::AABB& area)
    {
        for(auto entry = m_blocks.begin(); entry != m_blocks.end();)
        {
            auto& [block, content] = *entry;

            if(!math::intersects(block.getBounds(m_kind.spacing), area))
            {
                ++entry;
                continue;
            }

            const Block before = content;

            for(uint32_t i = 0; i < ProbeBlock::k_placeCount; ++i)
            {
                if(content.photos[i] && block.getCell(i).isInside(area, m_kind.spacing))
                    content.photos.reset(i);
            }

            content.lights &= content.photos;

            if(content.photos == before.photos)
            {
                ++entry;
                continue;
            }

            count(before, false);
            ++m_revision;

            if(content.photos.none())
            {
                entry = m_blocks.erase(entry);
                continue;
            }

            count(content, true);
            ++entry;
        }
    }

    bool ProbeIndex::contains(const ProbeCell& cell) const
    {
        const Block* content = find(ProbeBlock::of(cell));
        return content && content->photos[ProbeBlock::getIndex(cell)];
    }

    const ProbeIndex::Block* ProbeIndex::find(const ProbeBlock& block) const
    {
        const auto found = m_blocks.find(block);
        return found != m_blocks.end() ? &found->second : nullptr;
    }

    const ProbeIndex::Blocks& ProbeIndex::getBlocks() const
    {
        return m_blocks;
    }

    const ProbeKind& ProbeIndex::getKind() const
    {
        return m_kind;
    }

    const SceneLook& ProbeIndex::getScene() const
    {
        return m_scene;
    }

    uint32_t ProbeIndex::getPhotoCount() const
    {
        return m_photoCount;
    }

    uint64_t ProbeIndex::getBytes() const
    {
        return m_bytes;
    }

    uint64_t ProbeIndex::getRevision() const
    {
        return m_revision;
    }

    void ProbeIndex::count(const Block& content, bool isAdded)
    {
        const auto photos = static_cast<uint32_t>(content.photos.count());
        const uint64_t bytes = content.photoBytes + content.lightBytes;

        m_photoCount = isAdded ? m_photoCount + photos : m_photoCount - photos;
        m_bytes = isAdded ? m_bytes + bytes : m_bytes - bytes;
    }
} //namespace vlx::engine
