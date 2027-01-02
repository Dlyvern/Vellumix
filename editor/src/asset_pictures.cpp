#include "asset_pictures.hpp"

#include "engine/assets/asset_reference.hpp"

#include <algorithm>
#include <chrono>
#include <functional>
#include <span>
#include <utility>

namespace vlx::editor
{
    using engine::assets::MaterialFile;
    using engine::assets::PictureCache;
    using engine::assets::TexturePicture;

    AssetPictures::AssetPictures(core::ThreadPool& threadPool, const engine::assets::AssetDatabase& database) : m_threadPool(threadPool), m_database(database)
    {

    }

    void AssetPictures::clear()
    {
        m_entries.clear();
        m_reading.clear();
        m_missing.clear();
        m_drawings.clear();
    }

    void AssetPictures::refresh()
    {
        ++m_version;
    }

    void AssetPictures::request(const std::filesystem::path& asset)
    {
        Entry& entry = m_entries[asset];

        if(entry.lastRequest == m_update)
            return;

        entry.lastRequest = m_update;

        if(entry.version != m_version && !entry.busy)
            m_missing.push_back(asset);
    }

    void AssetPictures::update()
    {
        if(const uint64_t revision = m_database.getRevision(); revision != m_revision)
        {
            m_revision = revision;
            refresh();
        }

        collectResults();
        dropUnseenDrawings();
        startReading();
        removeUnseen();

        m_missing.clear();
        ++m_update;
    }

    std::optional<AssetPictures::Drawing> AssetPictures::takeDrawing()
    {
        if(m_drawings.empty())
            return std::nullopt;

        std::optional<Drawing> drawing = std::move(m_drawings.front());
        m_drawings.pop_front();
        return drawing;
    }

    void AssetPictures::finishDrawing(const Drawing& drawing, std::optional<TexturePicture> picture)
    {
        if(!m_entries.contains(drawing.asset))
            return;

        if(picture && !drawing.isStandIn)
        {
            const auto save = [cache = makeCache(), asset = drawing.asset, content = drawing.content, copy = *picture] { cache.save(asset, content, copy); };
            m_threadPool.submit(save);
        }

        finish(drawing.asset, drawing.version, {.content = drawing.content, .picture = std::move(picture)});
    }

    std::shared_ptr<const ui::Bitmap> AssetPictures::find(const std::filesystem::path& asset) const
    {
        const auto entry = m_entries.find(asset);
        return entry != m_entries.end() ? entry->second.picture : nullptr;
    }

    bool AssetPictures::isLoading() const
    {
        return std::ranges::any_of(m_entries, [this](const auto& item)
        {
            const Entry& entry = item.second;
            return entry.lastRequest == m_update && (entry.busy || entry.version != m_version);
        });
    }

    AssetPictures::Result AssetPictures::readTexture(const PictureCache& cache, const std::filesystem::path& texture, std::optional<uint64_t> known)
    {
        const PictureCache::Source source{texture, {}};
        const uint64_t content = PictureCache::readContent({&source, 1});

        if(content == known)
            return {.step = Step::Unchanged};

        if(std::optional<TexturePicture> saved = cache.load(texture, content))
            return {.content = content, .picture = std::move(saved)};

        TexturePicture picture;

        if(!engine::assets::loadTexturePicture(texture, k_side, picture))
            return {.content = content};

        cache.save(texture, content, picture);
        return {.content = content, .picture = std::move(picture)};
    }

    AssetPictures::Result AssetPictures::readMaterial(const engine::assets::MaterialPath& material)
    {
        Result result;

        if(engine::assets::loadMaterial(material, result.material))
            result.step = Step::MaterialRead;

        return result;
    }

    std::future<AssetPictures::Result> AssetPictures::checkMaterial(const std::filesystem::path& asset, MaterialFile material)
    {
        std::vector<PictureCache::Source> sources{{asset, {}}};

        if(const std::filesystem::path parent = m_database.getMaterialPath(asset).parent; !parent.empty())
            sources.push_back({parent, {}});

        for(const engine::assets::AssetReference& reference : material.getTextures())
        {
            if(const std::optional<std::filesystem::path> texture = m_database.findPath(reference))
                sources.push_back({*texture, m_database.getTextureSettings(*texture)});
        }

        const auto check = [cache = makeCache(), sources = std::move(sources), material = std::move(material), known = m_entries[asset].content]() -> Result
        {
            const uint64_t content = PictureCache::readContent(sources);

            if(content == known)
                return {.step = Step::Unchanged};

            if(std::optional<TexturePicture> saved = cache.load(sources.front().file, content))
                return {.content = content, .picture = std::move(saved)};

            return {.step = Step::NeedsDrawing, .content = content, .material = material};
        };

        return m_threadPool.submit(check);
    }

    void AssetPictures::collectResults()
    {
        std::erase_if(m_reading, [this](auto& entry)
        {
            auto& [asset, reading] = entry;

            if(reading.result.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                return false;

            Result result = reading.result.get();

            if(result.step == Step::MaterialRead)
            {
                reading.result = checkMaterial(asset, std::move(result.material));
                return false;
            }

            if(result.step == Step::NeedsDrawing)
                m_drawings.push_back({asset, std::move(result.material), *result.content, reading.version});
            else
                finish(asset, reading.version, std::move(result));

            return true;
        });
    }

    void AssetPictures::finish(const std::filesystem::path& asset, uint64_t version, Result result)
    {
        Entry& entry = m_entries[asset];
        entry.version = version;
        entry.busy = false;

        if(result.step == Step::Unchanged)
            return;

        std::optional<TexturePicture>& picture = result.picture;
        entry.content = result.content;
        entry.picture = picture ? ui::Bitmap::create(picture->width, picture->height, std::move(picture->pixels)) : nullptr;
    }

    void AssetPictures::dropUnseenDrawings()
    {
        std::erase_if(m_drawings, [this](const Drawing& drawing)
        {
            Entry& entry = m_entries[drawing.asset];
            entry.busy = entry.lastRequest == m_update;
            return !entry.busy;
        });
    }

    void AssetPictures::startReading()
    {
        constexpr size_t k_atOnce = 4;

        for(const std::filesystem::path& asset : m_missing)
        {
            if(m_reading.size() >= k_atOnce)
                break;

            Entry& entry = m_entries[asset];

            if(entry.busy)
                continue;

            entry.busy = true;

            if(asset.extension() == engine::assets::k_materialExtension)
                m_reading.emplace(asset, Reading{m_threadPool.submit([path = m_database.getMaterialPath(asset)] { return readMaterial(path); }), m_version});
            else
                m_reading.emplace(asset, Reading{m_threadPool.submit([asset, cache = makeCache(), known = entry.content] { return readTexture(cache, asset, known); }), m_version});
        }
    }

    void AssetPictures::removeUnseen()
    {
        if(m_entries.size() <= k_unseenPictures)
            return;

        std::vector<std::unordered_map<std::filesystem::path, Entry>::const_iterator> unseen;

        for(auto entry = m_entries.cbegin(); entry != m_entries.cend(); ++entry)
        {
            if(entry->second.lastRequest != m_update && !entry->second.busy)
                unseen.push_back(entry);
        }

        if(unseen.size() <= k_unseenPictures)
            return;

        std::ranges::sort(unseen, std::greater{}, [](const auto& entry) { return entry->second.lastRequest; });

        for(const auto& entry : std::span(unseen).subspan(k_unseenPictures))
            m_entries.erase(entry);
    }

    PictureCache AssetPictures::makeCache() const
    {
        return {m_database.getCacheDirectory(), m_database.getRoot()};
    }
} //namespace vlx::editor
