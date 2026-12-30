#include "material_picture_drawer.hpp"

#include "vellumix/gpu/command_queue.hpp"
#include "vellumix/gpu/texture.hpp"

#include <cstddef>
#include <utility>

namespace vlx::editor
{
    static constexpr size_t k_pictureBytes = size_t{AssetPictures::k_side} * AssetPictures::k_side * 4;

    MaterialPictureDrawer::MaterialPictureDrawer(gpu::Device& device, core::ThreadPool& threadPool, const engine::assets::AssetDatabase& database, MaterialCompiler& compiler, AssetPictures& pictures) : m_device(device), m_threadPool(threadPool), m_database(database), m_compiler(compiler), m_pictures(pictures)
    {

    }

    void MaterialPictureDrawer::clear()
    {
        m_jobs.clear();
    }

    void MaterialPictureDrawer::update()
    {
        finishJobs();
        startJobs();
        openCompiled();
        updateRenderer();

        for(Job& job : m_jobs)
        {
            if(!job.readback)
                job.preview->update();
        }
    }

    void MaterialPictureDrawer::render(gpu::CommandList& commands)
    {
        ++m_frame;

        for(Job& job : m_jobs)
        {
            if(!m_renderer || job.readback || job.failed || !job.preview->isComplete())
                continue;

            m_renderer->render(commands, *job.preview);

            if(!job.preview->isDrawn())
                continue;

            const gpu::Texture* picture = job.preview->getPicture();

            if(picture)
                job.readback = gpu::Buffer::create(m_device, {gpu::BufferUsage::Readback, nullptr, k_pictureBytes});

            job.failed = !job.readback;
            job.copiedFrame = m_frame;

            if(job.readback)
                commands.copyToBuffer(picture->getHandle(), *job.readback);

            return;
        }
    }

    void MaterialPictureDrawer::finishJobs()
    {
        std::erase_if(m_jobs, [this](const Job& job)
        {
            const bool isRead = job.readback && m_frame >= job.copiedFrame + gpu::CommandQueue::k_framesInFlight;

            if(!isRead && !job.failed)
                return false;

            m_pictures.finishDrawing(job.drawing, readPicture(job));
            return true;
        });
    }

    void MaterialPictureDrawer::startJobs()
    {
        constexpr size_t k_atOnce = 4;
        constexpr uint32_t k_textureSize = 512;

        while(m_jobs.size() < k_atOnce)
        {
            std::optional<AssetPictures::Drawing> drawing = m_pictures.takeDrawing();

            if(!drawing)
                return;

            Job& job = m_jobs.emplace_back();
            job.drawing = *std::move(drawing);
            job.preview = std::make_unique<engine::MaterialPreview>(m_device, m_threadPool, m_database);
            job.preview->setLook({.ballOnly = true});
            job.preview->setSize({AssetPictures::k_side, AssetPictures::k_side});
            job.preview->setMaximumTextureSize(k_textureSize);

            if(const auto& boxes = job.drawing.material.shader)
                job.shader = m_compiler.compile(*boxes, m_database.getCacheDirectory());
            else
                job.preview->open(job.drawing.material);
        }
    }

    void MaterialPictureDrawer::openCompiled()
    {
        for(Job& job : m_jobs)
        {
            if(!job.shader || !job.shader->getResult())
                continue;

            const std::shared_ptr<const engine::MaterialProgram>& program = job.shader->getResult()->program;
            job.preview->open(job.drawing.material, program);
            job.drawing.isStandIn = !program;
            job.shader.reset();
        }
    }

    void MaterialPictureDrawer::updateRenderer()
    {
        constexpr uint32_t k_keptUpdates = 300;

        if(m_jobs.empty())
        {
            if(m_renderer && ++m_idleUpdates > k_keptUpdates)
                m_renderer.reset();

            return;
        }

        m_idleUpdates = 0;

        if(!m_renderer)
            m_renderer = engine::MaterialPreviewRenderer::create(m_device);

        if(m_renderer)
            return;

        for(Job& job : m_jobs)
            job.failed = true;
    }

    std::optional<engine::assets::TexturePicture> MaterialPictureDrawer::readPicture(const Job& job)
    {
        const auto* pixels = job.readback ? static_cast<const uint8_t*>(job.readback->getMappedData()) : nullptr;

        if(!pixels)
            return std::nullopt;

        constexpr uint32_t k_side = AssetPictures::k_side;
        return engine::assets::TexturePicture{k_side, k_side, k_side, k_side, {pixels, pixels + k_pictureBytes}};
    }
} //namespace vlx::editor
