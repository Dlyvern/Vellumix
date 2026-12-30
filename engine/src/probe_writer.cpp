#include "probe_writer.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

namespace vlx::engine
{
    ProbeWriter::ProbeWriter(core::ThreadPool& threadPool) : m_threadPool(threadPool)
    {

    }

    void ProbeWriter::add(std::vector<ProbeCache::Changes> changes, const ProbeLighting& lighting)
    {
        m_lastResult = Result::Saved;
        m_wantsIndex = true;

        if(!changes.empty())
            m_steps.push_back({std::move(changes), lighting});
    }

    void ProbeWriter::addFill(ProbeFillResult fill)
    {
        m_fill = std::move(fill);
    }

    void ProbeWriter::copyTo(const ProbeFile& file)
    {
        m_steps.push_back({.copyTo = file});
    }

    void ProbeWriter::replaceEverything()
    {
        std::erase_if(m_steps, [](const Step& step) { return !step.copyTo; });
        m_replacesEverything = true;
        m_savedRevision = k_neverSaved;
    }

    void ProbeWriter::markSaved(const ProbeIndex& index)
    {
        m_savedRevision = index.getRevision();
    }

    void ProbeWriter::forget(const math::AABB& area, float fineSpacing)
    {
        if(m_job)
            m_forgotten.push_back(area);

        for(Step& step : m_steps)
        {
            for(ProbeCache::Changes& changes : step.changes)
                std::erase_if(changes.places, [&](const ProbeCache::Pictures& pictures) { return pictures.cell.isInside(area, fineSpacing); });
        }
    }

    void ProbeWriter::update(ProbeFile& file, ProbeIndex& index, ProbeCache* cache, const std::function<bool(const ProbeBlock&)>& isRead)
    {
        if(m_job && m_running.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
            finish(file, index, cache);

        if(!m_job)
            start(file, index, isRead);
    }

    void ProbeWriter::wait() const
    {
        if(m_running.valid())
            m_running.wait();
    }

    bool ProbeWriter::isWriting(const ProbeBlock& block) const
    {
        return m_written.contains(block);
    }

    bool ProbeWriter::isBusy() const
    {
        return m_job || !m_steps.empty() || m_wantsIndex || m_fill;
    }

    void ProbeWriter::forgetFailure()
    {
        m_lastResult = Result::Saved;
    }

    bool ProbeWriter::hasFailed() const
    {
        return m_lastResult != Result::Saved;
    }

    void ProbeWriter::finish(ProbeFile& file, ProbeIndex& index, ProbeCache* cache)
    {
        const Report report = m_running.get();
        const std::shared_ptr<const Job> job = std::exchange(m_job, nullptr);
        const std::vector<math::AABB> forgotten = std::exchange(m_forgotten, {});
        const bool hasSameKind = job->kind == index.getKind();

        m_written.clear();

        if(job->copyFrom)
            file = job->file;

        if(job->index && hasSameKind && report.result == Result::Saved)
            m_savedRevision = m_jobRevision;

        for(size_t i = 0; i < job->blocks.size(); ++i)
        {
            const ProbeCache::Changes& changes = job->blocks[i].changes;
            const bool isSaved = i < report.blocks.size();

            if(isSaved && hasSameKind)
            {
                ProbeIndex::Block content = report.blocks[i];

                for(uint32_t place = 0; place < ProbeBlock::k_placeCount; ++place)
                {
                    const ProbeCell cell = changes.block.getCell(place);

                    if(content.photos[place] && std::ranges::any_of(forgotten, [&](const math::AABB& area) { return cell.isInside(area, job->kind.spacing); }))
                        content.photos.reset(place);
                }

                content.lights &= content.photos;
                index.set(changes.block, content);
                m_wantsIndex = true;
            }

            if(cache)
                cache->finishWriting(changes, isSaved);
        }

        if(report.result == Result::Saved)
            return;

        m_lastResult = report.result;
        VLX_WARN("The light probes could not be saved, {}: {}", report.result == Result::DiskFull ? "the disk is almost full" : "the files can not be written", core::toUtf8(job->file.getFolder()));
        giveUp(cache);
    }

    void ProbeWriter::giveUp(ProbeCache* cache)
    {
        for(const Step& step : m_steps)
        {
            for(const ProbeCache::Changes& changes : step.changes)
            {
                if(cache)
                    cache->finishWriting(changes, false);
            }
        }

        m_steps.clear();
        m_fill.reset();
        m_wantsIndex = false;
    }

    void ProbeWriter::start(const ProbeFile& file, const ProbeIndex& index, const std::function<bool(const ProbeBlock&)>& isRead)
    {
        const bool isIndexOld = index.getRevision() != m_savedRevision;

        if(m_steps.empty() && !(m_wantsIndex && isIndexOld) && !m_fill)
        {
            m_wantsIndex = false;
            return;
        }

        Job job{.file = file, .kind = index.getKind()};

        if(!m_steps.empty() && m_steps.front().copyTo)
        {
            job.copyFrom = file;
            job.file = *m_steps.front().copyTo;
            m_steps.pop_front();
        }
        else
        {
            if(!m_steps.empty())
            {
                job.lighting = m_steps.front().lighting;
                job.blocks = takeBlocks(index, isRead);

                if(job.blocks.empty())
                    return;
            }
            else
            {
                job.fill = std::exchange(m_fill, std::nullopt);
            }

            job.removesOldBlocks = std::exchange(m_replacesEverything, false);
            m_wantsIndex = false;

            if(isIndexOld)
            {
                job.index = index;
                m_jobRevision = index.getRevision();
            }
        }

        for(const BlockWrite& block : job.blocks)
            m_written.insert(block.changes.block);

        m_job = std::make_shared<const Job>(std::move(job));
        m_running = m_threadPool.submit([job = m_job] { return run(*job); });
    }

    std::vector<ProbeWriter::BlockWrite> ProbeWriter::takeBlocks(const ProbeIndex& index, const std::function<bool(const ProbeBlock&)>& isRead)
    {
        constexpr uint64_t k_maxBytes = 64 * 1024 * 1024;

        std::vector<ProbeCache::Changes>& waiting = m_steps.front().changes;
        std::vector<ProbeCache::Changes> later;
        std::vector<BlockWrite> blocks;
        uint64_t bytes = 0;

        for(ProbeCache::Changes& changes : waiting)
        {
            if(bytes >= k_maxBytes || isRead(changes.block))
            {
                later.push_back(std::move(changes));
                continue;
            }

            const ProbeIndex::Block* saved = index.find(changes.block);
            bytes += changes.getBytes();
            blocks.push_back({std::move(changes), saved ? *saved : ProbeIndex::Block()});
        }

        waiting = std::move(later);

        if(waiting.empty())
            m_steps.pop_front();

        return blocks;
    }

    ProbeWriter::Report ProbeWriter::run(const Job& job)
    {
        if(job.copyFrom && !job.copyFrom->copyTo(job.file))
            return {Result::Failed};

        if((job.index && !job.file.writeIndex(*job.index)) || (job.fill && !job.file.writeFill(*job.fill)))
            return {job.file.hasRoom() ? Result::Failed : Result::DiskFull};

        if(job.removesOldBlocks)
            job.file.removeBlocks();

        Report report;

        for(const BlockWrite& block : job.blocks)
        {
            if(!job.file.hasRoom())
            {
                report.result = Result::DiskFull;
                break;
            }

            const std::optional<ProbeIndex::Block> written = write(job, block);

            if(!written)
            {
                report.result = Result::Failed;
                break;
            }

            report.blocks.push_back(*written);
        }

        return report;
    }

    std::optional<ProbeIndex::Block> ProbeWriter::write(const Job& job, const BlockWrite& block)
    {
        const ProbeBlock& place = block.changes.block;
        ProbeIndex::Block content = block.kept;

        std::vector<ProbeCache::Pictures> photos;
        std::vector<ProbeCache::Pictures> lights;
        ProbePlaces newPhotos;
        ProbePlaces newLights;

        for(const ProbeCache::Pictures& pictures : block.changes.places)
        {
            const uint32_t i = ProbeBlock::getIndex(pictures.cell);

            if(pictures.words)
            {
                photos.push_back(pictures);
                newPhotos.set(i);
            }

            if(pictures.light)
            {
                lights.push_back(pictures);
                newLights.set(i);
            }
        }

        const auto keepOld = [](std::vector<ProbeCache::Pictures> old, const ProbePlaces& kept, std::vector<ProbeCache::Pictures>& places)
        {
            for(ProbeCache::Pictures& pictures : old)
            {
                if(kept[ProbeBlock::getIndex(pictures.cell)])
                    places.push_back(std::move(pictures));
            }
        };

        if(newPhotos.any())
        {
            keepOld(job.file.readPhotos(job.kind, place), content.photos & ~newPhotos, photos);

            const std::optional<uint64_t> bytes = job.file.writePhotos(job.kind, place, photos);

            if(!bytes)
                return std::nullopt;

            content.photoBytes = *bytes;
            content.photos.reset();

            for(const ProbeCache::Pictures& pictures : photos)
                content.photos.set(ProbeBlock::getIndex(pictures.cell));
        }

        if(newLights.any())
        {
            std::vector<ProbeCache::Pictures> old = job.file.readLights(job.kind, place);

            if(!old.empty() && !old.front().light->lighting.isSimilar(job.lighting))
                old.clear();

            keepOld(std::move(old), content.lights & ~newLights, lights);

            const std::optional<uint64_t> bytes = job.file.writeLights(job.kind, place, job.lighting, lights);

            if(!bytes)
                return std::nullopt;

            content.lightBytes = *bytes;
            content.lights.reset();

            for(const ProbeCache::Pictures& pictures : lights)
                content.lights.set(ProbeBlock::getIndex(pictures.cell));
        }

        content.lights &= content.photos;
        return content;
    }
} //namespace vlx::engine
