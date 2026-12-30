#include "texture_document.hpp"

#include "vellumix/core/path.hpp"

#include <algorithm>
#include <chrono>
#include <memory>
#include <system_error>
#include <utility>

namespace vlx::editor
{
    using engine::assets::MipLevel;
    using engine::assets::TextureData;
    using engine::assets::TextureImport;
    using engine::assets::TextureImporter;
    using engine::assets::TextureKind;
    using engine::assets::TextureSettings;

    class TextureDocument::SettingsChange final : public history::Change
    {
    public:
        SettingsChange(TextureDocument& document, const TextureSettings& before, const TextureSettings& after) : m_document(document), m_before(before), m_after(after)
        {

        }

        void undo() override
        {
            m_document.apply(m_before);
        }

        void redo() override
        {
            m_document.apply(m_after);
        }

        bool absorb(const history::Change& newer) override
        {
            const auto* other = dynamic_cast<const SettingsChange*>(&newer);

            if(!other)
                return false;

            m_after = other->m_after;
            return true;
        }

    private:
        TextureDocument& m_document;
        TextureSettings m_before;
        TextureSettings m_after;
    };

    TextureDocument::TextureDocument(engine::assets::AssetDatabase& database, core::ThreadPool& threadPool, ImportSearch findImport) : m_database(database), m_threadPool(threadPool), m_findImport(std::move(findImport))
    {

    }

    void TextureDocument::open(const std::filesystem::path& texture)
    {
        m_path = texture;
        m_settings = m_database.getTextureSettings(m_path);
        m_use = m_findImport(m_path);
        m_isUsed = m_use.has_value();
        m_data.reset();
        m_info = {};
        m_fileMipmaps.clear();
        m_history.clear();
        startReading();
    }

    void TextureDocument::refresh()
    {
        const std::optional<TextureImport> use = m_findImport(m_path);
        m_isUsed = use.has_value();

        if(use)
            m_use = use;

        if(m_use && combine(*m_use, m_settings) != m_requested)
            startReading();
    }

    bool TextureDocument::update()
    {
        if(!isLoading() || m_reading.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;

        Loaded loaded = m_reading.get();

        if(!m_use)
        {
            m_use = loaded.use;
            m_requested = combine(loaded.use, m_settings);
        }

        m_data = std::move(loaded.data);
        m_info = {.fileWidth = loaded.file.width, .fileHeight = loaded.file.height, .fileBytes = loaded.fileBytes};
        m_fileMipmaps = std::move(loaded.file.mipmaps);

        if(m_data)
        {
            m_info.format = m_data->format;
            m_info.width = m_data->width;
            m_info.height = m_data->height;
            m_info.levels = static_cast<uint32_t>(m_data->mipmaps.size());
            m_info.memoryBytes = m_data->bytes.size();
        }

        return true;
    }

    std::optional<TextureData> TextureDocument::takeData()
    {
        return std::exchange(m_data, std::nullopt);
    }

    void TextureDocument::setCompressed(bool compressed)
    {
        if(!canCompress() || compressed == isCompressed())
            return;

        TextureSettings settings = m_settings;
        settings.compressed = compressed;
        change(settings, "Change Compression");
    }

    void TextureDocument::setGreenFlipped(bool flipped)
    {
        if(!canFlipGreen() || flipped == isGreenFlipped())
            return;

        TextureSettings settings = m_settings;
        settings.flipGreen = flipped;
        change(settings, "Flip Green");
    }

    void TextureDocument::setTiling(gpu::TextureTiling tiling)
    {
        if(tiling == getTiling())
            return;

        TextureSettings settings = m_settings;
        settings.tiling = tiling;
        change(settings, "Change Tiling");
    }

    void TextureDocument::chooseSize(size_t index)
    {
        const std::vector<TextureSize> sizes = getSizes();

        if(index >= sizes.size() || index == getChosenSize())
            return;

        TextureSettings settings = m_settings;
        settings.maximumSize = index == 0 ? engine::assets::k_fullSize : sizes[index].side;
        change(settings, "Change Maximum Size");
    }

    void TextureDocument::setAlwaysFullSize(bool alwaysFullSize)
    {
        if(alwaysFullSize == isAlwaysFullSize())
            return;

        TextureSettings settings = m_settings;
        settings.alwaysFullSize = alwaysFullSize;
        change(settings, "Change Always Full Size");
    }

    void TextureDocument::endFrame(bool interacting)
    {
        m_history.endFrame(interacting);
    }

    const std::filesystem::path& TextureDocument::getPath() const
    {
        return m_path;
    }

    std::string TextureDocument::getName() const
    {
        return core::toUtf8(m_path.filename());
    }

    const TextureInfo& TextureDocument::getInfo() const
    {
        return m_info;
    }

    history::History& TextureDocument::getHistory()
    {
        return m_history;
    }

    bool TextureDocument::isLoading() const
    {
        return m_reading.valid();
    }

    bool TextureDocument::isUsed() const
    {
        return m_isUsed;
    }

    std::optional<TextureKind> TextureDocument::getKind() const
    {
        return m_use ? std::optional(m_use->kind) : std::nullopt;
    }

    bool TextureDocument::isCompressed() const
    {
        return combine(m_use.value_or(TextureImport{}), m_settings).compressed;
    }

    bool TextureDocument::isGreenFlipped() const
    {
        return m_settings.flipGreen;
    }

    gpu::TextureTiling TextureDocument::getTiling() const
    {
        return m_settings.tiling;
    }

    bool TextureDocument::canCompress() const
    {
        return engine::assets::isImage(m_path);
    }

    bool TextureDocument::canFlipGreen() const
    {
        return canCompress() && getKind() == TextureKind::Normal;
    }

    uint64_t TextureDocument::getMemoryBytes(bool compressed) const
    {
        const std::vector<TextureSize> sizes = findSizes(compressed);
        return sizes.empty() ? 0 : sizes[getChosenSize()].memoryBytes;
    }

    std::vector<TextureSize> TextureDocument::getSizes() const
    {
        return findSizes(isCompressed());
    }

    size_t TextureDocument::getChosenSize() const
    {
        const std::vector<TextureSize> sizes = getSizes();
        const auto chosen = std::ranges::find_if(sizes, [this](const TextureSize& size) { return size.side <= m_settings.maximumSize; });

        if(sizes.empty())
            return 0;

        return std::min(static_cast<size_t>(chosen - sizes.begin()), sizes.size() - 1);
    }

    bool TextureDocument::canChooseSize() const
    {
        return getSizes().size() > 1;
    }

    bool TextureDocument::isAlwaysFullSize() const
    {
        return m_settings.alwaysFullSize;
    }

    std::vector<TextureSize> TextureDocument::findSizes(bool compressed) const
    {
        constexpr uint32_t k_smallestSide = 32;

        if(m_fileMipmaps.empty())
            return {};

        const TextureImport import{.kind = getKind().value_or(TextureKind::Color), .compressed = compressed};
        const std::vector<MipLevel> mipmaps = canCompress() ? TextureImporter::getMipmaps(import, m_info.fileWidth, m_info.fileHeight) : m_fileMipmaps;
        const uint64_t end = mipmaps.back().offset + mipmaps.back().size;

        std::vector<TextureSize> sizes;

        for(const MipLevel& level : mipmaps)
        {
            const uint32_t side = std::max(level.width, level.height);

            if(sizes.empty() || side >= k_smallestSide)
                sizes.push_back({side, end - level.offset});
        }

        return sizes;
    }

    TextureImport TextureDocument::combine(const TextureImport& use, const TextureSettings& settings)
    {
        TextureImport import = use;
        import.compressed = settings.compressed.value_or(use.compressed);
        import.flipGreen = use.kind == TextureKind::Normal && settings.flipGreen;
        import.maximumSize = settings.maximumSize;
        return import;
    }

    void TextureDocument::startReading()
    {
        m_requested = m_use ? std::optional(combine(*m_use, m_settings)) : std::nullopt;

        m_reading = m_threadPool.submit([importer = TextureImporter(m_database), path = m_path, use = m_use, settings = m_settings]
        {
            Loaded loaded;
            loaded.use = use.value_or(TextureImport{});

            if(!use)
                loaded.use.kind = TextureImporter::guessKind(path);

            TextureData data;

            if(importer.load(path, combine(loaded.use, settings), data) && engine::assets::loadTextureLayout(path, loaded.file))
                loaded.data = std::move(data);

            std::error_code error;
            const uintmax_t fileBytes = std::filesystem::file_size(path, error);
            loaded.fileBytes = error ? 0 : fileBytes;
            return loaded;
        });
    }

    void TextureDocument::change(const TextureSettings& settings, std::string_view label)
    {
        const TextureSettings before = m_settings;

        if(apply(settings))
            m_history.push(std::make_unique<SettingsChange>(*this, before, settings), label);
    }

    bool TextureDocument::apply(const TextureSettings& settings)
    {
        if(!m_database.setTextureSettings(m_path, settings))
            return false;

        m_settings = settings;

        if(onChanged)
            onChanged(m_path);

        refresh();
        return true;
    }
} //namespace vlx::editor
