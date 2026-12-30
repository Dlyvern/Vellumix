#ifndef VLX_EDITOR_TEXTURE_DOCUMENT_HPP
#define VLX_EDITOR_TEXTURE_DOCUMENT_HPP

#include "history/history.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_meta.hpp"
#include "engine/assets/texture_data.hpp"
#include "engine/assets/texture_import.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/texture_tiling.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <future>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace vlx::editor
{
    struct TextureInfo
    {
        gpu::Format format{gpu::Format::Undefined};
        uint32_t width{0};
        uint32_t height{0};
        uint32_t levels{0};
        uint64_t memoryBytes{0};
        uint32_t fileWidth{0};
        uint32_t fileHeight{0};
        uint64_t fileBytes{0};
    };

    struct TextureSize
    {
        uint32_t side{0};
        uint64_t memoryBytes{0};
    };

    class TextureDocument
    {
    public:
        using ImportSearch = std::function<std::optional<engine::assets::TextureImport>(const std::filesystem::path&)>;

        TextureDocument(engine::assets::AssetDatabase& database, core::ThreadPool& threadPool, ImportSearch findImport);
        TextureDocument(const TextureDocument&) = delete;
        TextureDocument& operator=(const TextureDocument&) = delete;

        void open(const std::filesystem::path& texture);
        void refresh();
        bool update();
        std::optional<engine::assets::TextureData> takeData();

        void setCompressed(bool compressed);
        void setGreenFlipped(bool flipped);
        void setTiling(gpu::TextureTiling tiling);
        void chooseSize(size_t index);
        void setAlwaysFullSize(bool alwaysFullSize);
        void endFrame(bool interacting);

        const std::filesystem::path& getPath() const;
        std::string getName() const;
        const TextureInfo& getInfo() const;
        history::History& getHistory();

        bool isLoading() const;
        bool isUsed() const;
        std::optional<engine::assets::TextureKind> getKind() const;
        bool isCompressed() const;
        bool isGreenFlipped() const;
        gpu::TextureTiling getTiling() const;
        bool canCompress() const;
        bool canFlipGreen() const;
        uint64_t getMemoryBytes(bool compressed) const;

        std::vector<TextureSize> getSizes() const;
        size_t getChosenSize() const;
        bool canChooseSize() const;
        bool isAlwaysFullSize() const;

        std::function<void(const std::filesystem::path&)> onChanged;

    private:
        class SettingsChange;

        struct Loaded
        {
            engine::assets::TextureImport use;
            std::optional<engine::assets::TextureData> data;
            engine::assets::TextureData file;
            uint64_t fileBytes{0};
        };

        static engine::assets::TextureImport combine(const engine::assets::TextureImport& use, const engine::assets::TextureSettings& settings);
        std::vector<TextureSize> findSizes(bool compressed) const;
        void startReading();
        void change(const engine::assets::TextureSettings& settings, std::string_view label);
        bool apply(const engine::assets::TextureSettings& settings);

        engine::assets::AssetDatabase& m_database;
        core::ThreadPool& m_threadPool;
        ImportSearch m_findImport;

        std::filesystem::path m_path;
        engine::assets::TextureSettings m_settings;
        std::optional<engine::assets::TextureImport> m_use;
        std::optional<engine::assets::TextureImport> m_requested;
        bool m_isUsed{false};

        std::future<Loaded> m_reading;
        std::optional<engine::assets::TextureData> m_data;
        TextureInfo m_info;
        std::vector<engine::assets::MipLevel> m_fileMipmaps;
        history::History m_history;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_TEXTURE_DOCUMENT_HPP
