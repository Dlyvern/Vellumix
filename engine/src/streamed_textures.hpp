#ifndef VLX_ENGINE_STREAMED_TEXTURES_HPP
#define VLX_ENGINE_STREAMED_TEXTURES_HPP

#include "engine/asset_store.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/streaming/file_streamer.hpp"
#include "engine/texture_needs.hpp"
#include "engine/texture_streaming.hpp"

#include "assets/texture_file.hpp"
#include "load_budget.hpp"
#include "texture_levels.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/texture.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace vlx::engine
{
    class StreamedTextures
    {
    public:
        struct NewTexture
        {
            TextureId id;
            assets::TextureFile file;
            uint32_t loadedSide{0};
            uint32_t maximumSide{assets::k_fullSize};
            bool srgb{false};
            bool isCutout{false};
            bool alwaysFullSize{false};
            bool alwaysStreams{false};
        };

        StreamedTextures(gpu::Device& device, AssetStore& assets, FileStreamer& streamer, core::ThreadPool& threadPool);
        StreamedTextures(const StreamedTextures&) = delete;
        StreamedTextures& operator=(const StreamedTextures&) = delete;

        bool setSettings(const TextureStreamingSettings& settings);
        void setMaximumSide(uint32_t side);
        bool isEnabled() const;

        void add(NewTexture texture);
        void setAlwaysFullSize(TextureId id, bool alwaysFullSize);
        void clear();

        bool wantsChoice(const TextureNeeds& needs) const;
        void chooseLevels(const TextureNeeds& needs, int64_t freeMemory);
        void update(LoadBudget& budget);

        void restartSettling();
        bool isSettled() const;
        const TextureStreamingStats& getStats() const;
        uint32_t getLoadedSide(TextureId id) const;

    private:
        using Clock = TextureLevels::Clock;

        struct ReadLevels
        {
            assets::TextureData data;
            std::unique_ptr<gpu::TextureMemory> memory;
        };

        struct Swap
        {
            uint32_t level{0};
            StreamRequest<ReadLevels> request;
            std::optional<ReadLevels> read;
            std::unique_ptr<gpu::Texture> texture;
        };

        struct Entry
        {
            TextureId id;
            assets::TextureFile file;
            uint32_t maximumSide{assets::k_fullSize};
            uint32_t loaded{0};
            float distance{0.0f};
            bool srgb{false};
            bool isCutout{false};
            bool alwaysFullSize{false};
            bool alwaysStreams{false};
            bool isVisible{false};
            bool hasFailed{false};
            std::optional<Swap> swap;
        };

        bool needsView() const;
        void removeUnused();
        void setLimits(size_t index);
        void findNeeds(const TextureNeeds& needs);
        void setMemoryLimit(int64_t freeMemory);
        void cancelUselessSwaps();
        void startSwaps();
        std::optional<size_t> findNextSwap(uint64_t plannedBytes) const;
        void startSwap(size_t index);
        void finishSwaps(LoadBudget& budget);
        bool upload(Entry& entry, LoadBudget& budget);
        void giveUp(size_t index);
        void countBytes();

        gpu::Device& m_device;
        AssetStore& m_assets;
        FileStreamer& m_streamer;
        core::ThreadPool& m_threadPool;

        TextureStreamingSettings m_settings;
        uint32_t m_maximumSide{assets::k_fullSize};
        std::vector<Entry> m_entries;
        std::vector<TextureLevels::Texture> m_levels;
        std::vector<TextureNeed> m_needs;
        uint64_t m_memoryLimit{UINT64_MAX};
        uint64_t m_round{0};
        uint64_t m_settledRound{0};
        Clock::time_point m_lastRound;
        bool m_isOutdated{false};
        TextureStreamingStats m_stats;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_STREAMED_TEXTURES_HPP
