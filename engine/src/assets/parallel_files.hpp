#ifndef VLX_ENGINE_ASSETS_PARALLEL_FILES_HPP
#define VLX_ENGINE_ASSETS_PARALLEL_FILES_HPP

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <thread>
#include <vector>

namespace vlx::engine::assets
{
    template<typename Fn>
    void forEachFileInParallel(size_t count, const Fn& fn)
    {
        constexpr size_t k_maxThreads = 8;
        constexpr size_t k_filesPerThread = 8;

        std::atomic<size_t> next{0};

        const auto work = [&]
        {
            for(size_t i = next++; i < count; i = next++)
                fn(i);
        };

        std::vector<std::jthread> threads;
        const size_t threadCount = std::min(count / k_filesPerThread, k_maxThreads);

        for(size_t i = 1; i < threadCount; ++i)
            threads.emplace_back(work);

        work();
    }
} //namespace vlx::engine::assets

#endif //VLX_ENGINE_ASSETS_PARALLEL_FILES_HPP
