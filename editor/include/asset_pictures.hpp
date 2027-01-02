#ifndef VLX_EDITOR_ASSET_PICTURES_HPP
#define VLX_EDITOR_ASSET_PICTURES_HPP

#include "engine/assets/asset_database.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/picture_cache.hpp"
#include "engine/assets/texture_picture.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/ui/bitmap.hpp"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

namespace vlx::editor
{
    class AssetPictures
    {
    public:
        static constexpr uint32_t k_side = 256;
        static constexpr size_t k_unseenPictures = 128;

        struct Drawing
        {
            std::filesystem::path asset;
            engine::assets::MaterialFile material;
            uint64_t content{0};
            uint64_t version{0};
            bool isStandIn{false};
        };

        AssetPictures(core::ThreadPool& threadPool, const engine::assets::AssetDatabase& database);
        AssetPictures(const AssetPictures&) = delete;
        AssetPictures& operator=(const AssetPictures&) = delete;

        void clear();
        void refresh();

        void request(const std::filesystem::path& asset);
        void update();

        std::optional<Drawing> takeDrawing();
        void finishDrawing(const Drawing& drawing, std::optional<engine::assets::TexturePicture> picture);

        std::shared_ptr<const ui::Bitmap> find(const std::filesystem::path& asset) const;
        bool isLoading() const;

    private:
        enum class Step
        {
            MaterialRead,
            NeedsDrawing,
            Unchanged,
            Finished
        };

        struct Result
        {
            Step step{Step::Finished};
            std::optional<uint64_t> content;
            std::optional<engine::assets::TexturePicture> picture;
            engine::assets::MaterialFile material;
        };

        struct Reading
        {
            std::future<Result> result;
            uint64_t version{0};
        };

        struct Entry
        {
            std::shared_ptr<const ui::Bitmap> picture;
            std::optional<uint64_t> content;
            uint64_t version{0};
            uint64_t lastRequest{0};
            bool busy{false};
        };

        static Result readTexture(const engine::assets::PictureCache& cache, const std::filesystem::path& texture, std::optional<uint64_t> known);
        static Result readMaterial(const engine::assets::MaterialPath& material);
        std::future<Result> checkMaterial(const std::filesystem::path& asset, engine::assets::MaterialFile material);

        void collectResults();
        void finish(const std::filesystem::path& asset, uint64_t version, Result result);
        void dropUnseenDrawings();
        void startReading();
        void removeUnseen();
        engine::assets::PictureCache makeCache() const;

        core::ThreadPool& m_threadPool;
        const engine::assets::AssetDatabase& m_database;

        std::unordered_map<std::filesystem::path, Entry> m_entries;
        std::unordered_map<std::filesystem::path, Reading> m_reading;
        std::vector<std::filesystem::path> m_missing;
        std::deque<Drawing> m_drawings;
        uint64_t m_revision{0};
        uint64_t m_version{1};
        uint64_t m_update{1};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_ASSET_PICTURES_HPP
