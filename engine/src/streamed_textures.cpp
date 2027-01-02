#include "streamed_textures.hpp"

#include "engine/upload.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/core/path.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <tuple>
#include <utility>

namespace vlx::engine
{
    namespace
    {
        constexpr uint32_t k_smallestSide = 128;
        constexpr uint32_t k_smallestCutoutSide = 512;
        constexpr uint64_t k_mostSwapBytes = 64 * 1024 * 1024;
        constexpr size_t k_mostSwaps = 64;
    } //namespace

    StreamedTextures::StreamedTextures(gpu::Device& device, AssetStore& assets, FileStreamer& streamer, core::ThreadPool& threadPool) : m_device(device), m_assets(assets), m_streamer(streamer), m_threadPool(threadPool)
    {

    }

    bool StreamedTextures::setSettings(const TextureStreamingSettings& settings)
    {
        if(settings == m_settings)
            return false;

        m_settings = settings;
        m_isOutdated = true;
        return true;
    }

    void StreamedTextures::setMaximumSide(uint32_t side)
    {
        if(side == m_maximumSide)
            return;

        m_maximumSide = side;
        m_isOutdated = true;

        for(size_t index = 0; index < m_entries.size(); ++index)
            setLimits(index);
    }

    bool StreamedTextures::isEnabled() const
    {
        return m_settings.enabled;
    }

    void StreamedTextures::add(NewTexture texture)
    {
        Entry& entry = m_entries.emplace_back();
        entry.id = texture.id;
        entry.file = std::move(texture.file);
        entry.maximumSide = texture.maximumSide;
        entry.loaded = entry.file.findLevel(texture.loadedSide);
        entry.srgb = texture.srgb;
        entry.isCutout = texture.isCutout;
        entry.alwaysFullSize = texture.alwaysFullSize;
        entry.alwaysStreams = texture.alwaysStreams;

        const assets::TextureData& layout = entry.file.layout;

        TextureLevels::Texture& levels = m_levels.emplace_back();
        levels.shorterSide = std::min(layout.width, layout.height);
        levels.lastNeeded = Clock::now();

        for(uint32_t level = 0; level < layout.mipmaps.size(); ++level)
            levels.bytes.push_back(entry.file.getBytes(level));

        setLimits(m_entries.size() - 1);
        levels.kept = std::clamp(entry.loaded, levels.finest, levels.coarsest);
        levels.wanted = levels.kept;

        m_assets.setMissingLevels(entry.id, levels.kept - levels.finest);
        m_isOutdated = true;
    }

    void StreamedTextures::setAlwaysFullSize(TextureId id, bool alwaysFullSize)
    {
        for(size_t index = 0; index < m_entries.size(); ++index)
        {
            Entry& entry = m_entries[index];

            if(entry.id != id || entry.alwaysFullSize == alwaysFullSize)
                continue;

            entry.alwaysFullSize = alwaysFullSize;
            setLimits(index);
            m_isOutdated = true;
        }
    }

    void StreamedTextures::clear()
    {
        m_entries.clear();
        m_levels.clear();
        m_stats = {};
    }

    void StreamedTextures::setLimits(size_t index)
    {
        const Entry& entry = m_entries[index];

        if(entry.hasFailed)
            return;

        const uint32_t smallestSide = entry.isCutout ? k_smallestCutoutSide : k_smallestSide;

        TextureLevels::Texture& levels = m_levels[index];
        levels.finest = entry.file.findLevel(std::min(entry.maximumSide, m_maximumSide));
        levels.coarsest = entry.alwaysFullSize ? levels.finest : std::max(levels.finest, entry.file.findLevel(smallestSide));
    }

    bool StreamedTextures::wantsChoice(const TextureNeeds& needs) const
    {
        return m_isOutdated || (needs.getRound() != m_round && needsView());
    }

    bool StreamedTextures::needsView() const
    {
        return m_settings.enabled || std::ranges::any_of(m_entries, &Entry::alwaysStreams);
    }

    void StreamedTextures::update(LoadBudget& budget)
    {
        if(m_stats.waiting == 0)
            return;

        startSwaps();
        finishSwaps(budget);
        countBytes();
    }

    void StreamedTextures::removeUnused()
    {
        size_t kept = 0;

        for(size_t index = 0; index < m_entries.size(); ++index)
        {
            if(!m_assets.get(m_entries[index].id))
                continue;

            if(kept != index)
            {
                m_entries[kept] = std::move(m_entries[index]);
                m_levels[kept] = std::move(m_levels[index]);
            }

            ++kept;
        }

        m_entries.resize(kept);
        m_levels.resize(kept);
    }

    void StreamedTextures::chooseLevels(const TextureNeeds& needs, int64_t freeMemory)
    {
        const Clock::time_point now = Clock::now();

        if(needs.getRound() != m_round)
            m_lastRound = now;

        m_round = needs.getRound();
        m_isOutdated = false;

        removeUnused();
        setMemoryLimit(freeMemory);

        findNeeds(needs);

        for(size_t index = 0; index < m_entries.size(); ++index)
        {
            if(!m_settings.enabled && !m_entries[index].alwaysStreams)
                m_needs[index] = {0.0f, 0.0f, true};

            m_entries[index].distance = m_needs[index].distance;
            m_entries[index].isVisible = m_needs[index].isVisible;
            TextureLevels::setNeed(m_levels[index], m_needs[index], now);
        }

        TextureLevels::choose(m_levels, m_memoryLimit, now);
        cancelUselessSwaps();
        countBytes();
    }

    void StreamedTextures::findNeeds(const TextureNeeds& needs)
    {
        std::vector<TextureNeed> byTexture;

        m_assets.eachMaterial([&](MaterialId id, const Material& material)
        {
            TextureNeed need = needs.get(id);

            if(!need.isNeeded())
                return;

            need.uvPerPixel *= std::min(std::abs(material.repeat.x), std::abs(material.repeat.y));

            const auto add = [&byTexture, &need](TextureId texture, float repeat = 1.0f)
            {
                if(!texture.valid())
                    return;

                if(texture.index >= byTexture.size())
                    byTexture.resize(texture.index + 1);

                TextureNeed repeated = need;
                repeated.uvPerPixel *= repeat;
                byTexture[texture.index].add(repeated);
            };

            for(const TextureId texture : {material.baseColor, material.normal, material.orm, material.emissive})
                add(texture);

            for(const ShaderValue& value : material.shaderValues)
                add(value.texture.value_or(TextureId{}), value.smallestRepeat);
        });

        m_needs.assign(m_entries.size(), {});

        for(size_t index = 0; index < m_entries.size(); ++index)
        {
            if(const uint32_t texture = m_entries[index].id.index; texture < byTexture.size())
                m_needs[index] = byTexture[texture];
        }
    }

    void StreamedTextures::setMemoryLimit(int64_t freeMemory)
    {
        constexpr uint64_t k_megabyte = 1024 * 1024;
        constexpr uint64_t k_leastGrowth = 128 * k_megabyte;

        if(!m_settings.enabled)
        {
            m_memoryLimit = UINT64_MAX;
            return;
        }

        int64_t usable = freeMemory + static_cast<int64_t>(m_stats.loadedBytes);

        for(const Entry& entry : m_entries)
        {
            if(entry.swap && (entry.swap->read || entry.swap->request.isReady()))
                usable += static_cast<int64_t>(entry.file.getBytes(entry.swap->level));
        }

        const uint64_t wanted = m_settings.memoryMegabytes > 0 ? static_cast<uint64_t>(m_settings.memoryMegabytes) * k_megabyte : UINT64_MAX;
        const uint64_t limit = std::min(static_cast<uint64_t>(std::max<int64_t>(usable, 0)), wanted);

        if(limit < m_memoryLimit || limit - m_memoryLimit >= k_leastGrowth || limit == wanted)
            m_memoryLimit = limit;
    }

    void StreamedTextures::cancelUselessSwaps()
    {
        for(size_t index = 0; index < m_entries.size(); ++index)
        {
            Entry& entry = m_entries[index];

            if(!entry.swap || entry.swap->read || entry.swap->request.isReady())
                continue;

            const auto [low, high] = std::minmax(entry.loaded, m_levels[index].wanted);
            const uint32_t level = entry.swap->level;

            if(level < low || level > high || level == entry.loaded)
                entry.swap.reset();
        }
    }

    void StreamedTextures::startSwaps()
    {
        uint64_t bytes = 0;
        uint64_t plannedBytes = m_stats.loadedBytes;
        size_t count = 0;

        const auto plan = [&](const Entry& entry)
        {
            bytes += entry.file.getBytes(entry.swap->level);
            plannedBytes += entry.file.getBytes(entry.swap->level);
            plannedBytes -= entry.file.getBytes(entry.loaded);
            ++count;
        };

        for(const Entry& entry : m_entries)
        {
            if(entry.swap)
                plan(entry);
        }

        while(count < k_mostSwaps && bytes < k_mostSwapBytes)
        {
            const std::optional<size_t> next = findNextSwap(plannedBytes);

            if(!next)
                return;

            startSwap(*next);
            plan(m_entries[*next]);
        }
    }

    std::optional<size_t> StreamedTextures::findNextSwap(uint64_t plannedBytes) const
    {
        using Urgency = std::tuple<bool, bool, int64_t, float>;

        const bool isFull = plannedBytes >= m_memoryLimit;
        std::optional<size_t> best;
        Urgency bestUrgency;

        for(size_t index = 0; index < m_entries.size(); ++index)
        {
            const Entry& entry = m_entries[index];
            const TextureLevels::Texture& levels = m_levels[index];

            if(entry.swap || levels.wanted == entry.loaded)
                continue;

            const bool getsSharper = levels.wanted < entry.loaded;
            const int64_t levelCount = std::abs(int64_t{entry.loaded} - levels.wanted);
            const Urgency urgency{getsSharper != isFull, entry.isVisible, levelCount, -entry.distance};

            if(best && urgency <= bestUrgency)
                continue;

            best = index;
            bestUrgency = urgency;
        }

        return best;
    }

    void StreamedTextures::startSwap(size_t index)
    {
        Entry& entry = m_entries[index];
        const uint32_t level = m_levels[index].wanted;
        const StreamPriority priority{entry.distance, StreamRank::Textures};

        entry.swap.emplace();
        entry.swap->level = level;
        entry.swap->request = m_streamer.load<ReadLevels>(entry.file.getPlace(level), priority, [&device = m_device, file = entry.file, level, srgb = entry.srgb](std::span<const std::byte> bytes) -> std::optional<ReadLevels>
        {
            std::optional<assets::TextureData> data = file.unpack(level, bytes);

            if(!data)
                return std::nullopt;

            std::unique_ptr<gpu::TextureMemory> memory = gpu::TextureMemory::create(device, describeTexture(*data, srgb));
            return ReadLevels{std::move(*data), std::move(memory)};
        });
    }

    void StreamedTextures::finishSwaps(LoadBudget& budget)
    {
        for(size_t index = 0; index < m_entries.size(); ++index)
        {
            Entry& entry = m_entries[index];

            if(!entry.swap || (!entry.swap->read && !entry.swap->request.isReady()))
                continue;

            if(budget.isSpent())
                return;

            if(!entry.swap->read)
                entry.swap->read = entry.swap->request.take();

            if(!entry.swap->read || !upload(entry, budget))
            {
                giveUp(index);
                continue;
            }

            Swap& swap = *entry.swap;

            if(swap.texture->getMissingBytes() > 0)
                return;

            const bool changesShape = entry.isCutout && entry.loaded > entry.file.findLevel(k_smallestCutoutSide);

            m_assets.replace(entry.id, std::move(swap.texture), swap.level - m_levels[index].finest, changesShape);
            m_threadPool.submit([unneeded = std::move(swap.read)] {});
            entry.loaded = swap.level;
            entry.swap.reset();
        }
    }

    bool StreamedTextures::upload(Entry& entry, LoadBudget& budget)
    {
        Swap& swap = *entry.swap;
        const assets::TextureData& data = swap.read->data;

        if(!swap.texture)
        {
            gpu::TextureDesc desc = describeTexture(data, entry.srgb);
            desc.data = nullptr;
            swap.texture = gpu::Texture::create(m_device, desc, std::move(swap.read->memory));
        }

        while(swap.texture && swap.texture->getMissingBytes() > 0 && !budget.isSpent())
        {
            const uint64_t part = std::min(budget.getNextPart(), swap.texture->getMissingBytes());
            budget.spend(part);

            if(!swap.texture->uploadNextPart(data.bytes.data(), part))
                swap.texture.reset();
        }

        return swap.texture != nullptr;
    }

    void StreamedTextures::giveUp(size_t index)
    {
        Entry& entry = m_entries[index];
        TextureLevels::Texture& levels = m_levels[index];

        VLX_WARN("Texture {} could not be read again and keeps its size", core::toUtf8(entry.file.path.filename()));

        entry.swap.reset();
        entry.hasFailed = true;
        levels.finest = entry.loaded;
        levels.coarsest = entry.loaded;
        levels.kept = entry.loaded;
        levels.wanted = entry.loaded;
    }

    void StreamedTextures::countBytes()
    {
        m_stats = {};
        m_stats.textures = static_cast<uint32_t>(m_entries.size());
        m_stats.wantedBytes = TextureLevels::getWantedBytes(m_levels);
        m_stats.memoryLimit = m_memoryLimit == UINT64_MAX ? 0 : m_memoryLimit;

        for(size_t index = 0; index < m_entries.size(); ++index)
        {
            const Entry& entry = m_entries[index];

            m_stats.loadedBytes += entry.file.getBytes(entry.loaded);
            m_stats.fullBytes += entry.file.getBytes(m_levels[index].finest);
            m_stats.waiting += entry.swap || entry.loaded != m_levels[index].wanted;
        }
    }

    void StreamedTextures::restartSettling()
    {
        constexpr uint64_t k_settlingRounds = 2;

        m_settledRound = m_round + k_settlingRounds;
        m_lastRound = Clock::now();
    }

    bool StreamedTextures::isSettled() const
    {
        constexpr std::chrono::milliseconds k_longestRound{2000};

        if(m_isOutdated || m_stats.waiting > 0)
            return false;

        return !m_settings.enabled || m_round >= m_settledRound || Clock::now() - m_lastRound > k_longestRound;
    }

    uint32_t StreamedTextures::getLoadedSide(TextureId id) const
    {
        const auto entry = std::ranges::find(m_entries, id, &Entry::id);

        if(entry == m_entries.end())
            return 0;

        const assets::MipLevel& level = entry->file.layout.mipmaps[entry->loaded];
        return std::max(level.width, level.height);
    }

    const TextureStreamingStats& StreamedTextures::getStats() const
    {
        return m_stats;
    }
} //namespace vlx::engine
