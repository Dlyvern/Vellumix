#ifndef VLX_ENGINE_PROBE_WRITER_HPP
#define VLX_ENGINE_PROBE_WRITER_HPP

#include "probe_block.hpp"
#include "probe_cache.hpp"
#include "probe_file.hpp"
#include "probe_fill_result.hpp"
#include "probe_index.hpp"
#include "probe_light.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/math/aabb.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <unordered_set>
#include <vector>

namespace vlx::engine
{
    class ProbeWriter
    {
    public:
        explicit ProbeWriter(core::ThreadPool& threadPool);

        void add(std::vector<ProbeCache::Changes> changes, const ProbeLighting& lighting);
        void addFill(ProbeFillResult fill);
        void copyTo(const ProbeFile& file);
        void replaceEverything();
        void markSaved(const ProbeIndex& index);
        void forget(const math::AABB& area, float fineSpacing);

        void update(ProbeFile& file, ProbeIndex& index, ProbeCache* cache, const std::function<bool(const ProbeBlock&)>& isRead);
        void wait() const;

        bool isWriting(const ProbeBlock& block) const;
        bool isBusy() const;
        void forgetFailure();
        bool hasFailed() const;

    private:
        static constexpr uint64_t k_neverSaved = UINT64_MAX;

        enum class Result
        {
            Saved,
            DiskFull,
            Failed
        };

        struct Step
        {
            std::vector<ProbeCache::Changes> changes;
            ProbeLighting lighting;
            std::optional<ProbeFile> copyTo;
        };

        struct BlockWrite
        {
            ProbeCache::Changes changes;
            ProbeIndex::Block kept;
        };

        struct Job
        {
            ProbeFile file;
            std::optional<ProbeFile> copyFrom;
            std::optional<ProbeIndex> index;
            std::optional<ProbeFillResult> fill;
            bool removesOldBlocks{false};
            ProbeKind kind;
            ProbeLighting lighting;
            std::vector<BlockWrite> blocks;
        };

        struct Report
        {
            Result result{Result::Saved};
            std::vector<ProbeIndex::Block> blocks;
        };

        static Report run(const Job& job);
        static std::optional<ProbeIndex::Block> write(const Job& job, const BlockWrite& block);

        void finish(ProbeFile& file, ProbeIndex& index, ProbeCache* cache);
        void giveUp(ProbeCache* cache);
        void start(const ProbeFile& file, const ProbeIndex& index, const std::function<bool(const ProbeBlock&)>& isRead);
        std::vector<BlockWrite> takeBlocks(const ProbeIndex& index, const std::function<bool(const ProbeBlock&)>& isRead);

        core::ThreadPool& m_threadPool;

        std::deque<Step> m_steps;
        std::optional<ProbeFillResult> m_fill;
        bool m_replacesEverything{false};
        bool m_wantsIndex{false};
        uint64_t m_savedRevision{k_neverSaved};
        Result m_lastResult{Result::Saved};

        std::shared_ptr<const Job> m_job;
        std::future<Report> m_running;
        std::unordered_set<ProbeBlock, ProbeBlockHash> m_written;
        std::vector<math::AABB> m_forgotten;
        uint64_t m_jobRevision{0};
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_PROBE_WRITER_HPP
