#ifndef VLX_EDITOR_TEXTURE_PICTURES_HPP
#define VLX_EDITOR_TEXTURE_PICTURES_HPP

#include "engine/assets/asset_database.hpp"
#include "engine/assets/asset_reference.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/assets/texture_picture.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/ui/bitmap.hpp"

#include <cstdint>
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <unordered_map>

namespace vlx::editor
{
    class TexturePictures
    {
    public:
        static constexpr float k_largeSize = 180.0f;

        struct Picture
        {
            std::shared_ptr<const ui::Bitmap> small;
            std::shared_ptr<const ui::Bitmap> large;
            uint32_t width{0};
            uint32_t height{0};
        };

        TexturePictures(core::ThreadPool& threadPool, const engine::assets::AssetDatabase& database, float scale);
        TexturePictures(const TexturePictures&) = delete;
        TexturePictures& operator=(const TexturePictures&) = delete;

        void clear();
        void request(const engine::assets::MaterialFile& material);
        bool update();

        const Picture* find(const engine::assets::AssetReference& texture) const;
        std::string describe(const engine::assets::AssetReference& texture) const;
        std::string getSizeText(const engine::assets::AssetReference& texture) const;

    private:
        struct Loaded
        {
            engine::assets::TexturePicture small;
            engine::assets::TexturePicture large;
        };

        static Loaded load(const std::filesystem::path& file, uint32_t smallSide, uint32_t largeSide);

        core::ThreadPool& m_threadPool;
        const engine::assets::AssetDatabase& m_database;
        uint32_t m_smallSide{0};
        uint32_t m_largeSide{0};

        std::unordered_map<std::filesystem::path, Picture> m_pictures;
        std::unordered_map<std::filesystem::path, std::future<Loaded>> m_loading;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_TEXTURE_PICTURES_HPP
