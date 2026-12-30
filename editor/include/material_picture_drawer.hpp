#ifndef VLX_EDITOR_MATERIAL_PICTURE_DRAWER_HPP
#define VLX_EDITOR_MATERIAL_PICTURE_DRAWER_HPP

#include "asset_pictures.hpp"
#include "shader/material_compiler.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/texture_picture.hpp"
#include "engine/material_preview.hpp"
#include "engine/material_preview_renderer.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/buffer.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace vlx::editor
{
    class MaterialPictureDrawer
    {
    public:
        MaterialPictureDrawer(gpu::Device& device, core::ThreadPool& threadPool, const engine::assets::AssetDatabase& database, MaterialCompiler& compiler, AssetPictures& pictures);
        MaterialPictureDrawer(const MaterialPictureDrawer&) = delete;
        MaterialPictureDrawer& operator=(const MaterialPictureDrawer&) = delete;

        void clear();
        void update();
        void render(gpu::CommandList& commands);

    private:
        struct Job
        {
            AssetPictures::Drawing drawing;
            std::shared_ptr<const MaterialCompiler::Job> shader;
            std::unique_ptr<engine::MaterialPreview> preview;
            std::unique_ptr<gpu::Buffer> readback;
            uint64_t copiedFrame{0};
            bool failed{false};
        };

        void finishJobs();
        void startJobs();
        void openCompiled();
        void updateRenderer();
        static std::optional<engine::assets::TexturePicture> readPicture(const Job& job);

        gpu::Device& m_device;
        core::ThreadPool& m_threadPool;
        const engine::assets::AssetDatabase& m_database;
        MaterialCompiler& m_compiler;
        AssetPictures& m_pictures;

        std::vector<Job> m_jobs;
        std::unique_ptr<engine::MaterialPreviewRenderer> m_renderer;
        uint64_t m_frame{0};
        uint32_t m_idleUpdates{0};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_MATERIAL_PICTURE_DRAWER_HPP
