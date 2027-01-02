#ifndef VLX_EDITOR_PREVIEW_VIEW_HPP
#define VLX_EDITOR_PREVIEW_VIEW_HPP

#include "editor_settings.hpp"
#include "property_list.hpp"

#include "engine/assets/asset_database.hpp"
#include "engine/assets/material_file.hpp"
#include "engine/material_preview.hpp"
#include "engine/material_preview_renderer.hpp"
#include "engine/material_program.hpp"

#include "vellumix/core/thread_pool.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/ui/widget.hpp"

#include <chrono>
#include <memory>

namespace vlx::editor
{
    struct PreviewDesc
    {
        gpu::Device& device;
        core::ThreadPool& threadPool;
        engine::assets::AssetDatabase& database;
        const EditorSettings& settings;
        float scale{1.0f};
    };

    class PreviewView : public ui::Widget
    {
    public:
        explicit PreviewView(const PreviewDesc& desc);

        void open(const engine::assets::MaterialFile& material, std::shared_ptr<const engine::MaterialProgram> program);
        void setMaterial(const engine::assets::MaterialFile& material, std::shared_ptr<const engine::MaterialProgram> program);
        void setRunning(bool running);
        bool isRunning() const;

        void update();
        void render(gpu::CommandList& commands, engine::MaterialPreviewRenderer& renderer);

    private:
        using Clock = std::chrono::steady_clock;

        class Picture;

        float takePassedSeconds();

        PreviewDesc m_desc;
        engine::assets::MaterialFile m_material;
        std::shared_ptr<const engine::MaterialProgram> m_program;
        engine::PreviewLight m_light;
        std::unique_ptr<engine::MaterialPreview> m_preview;
        Clock::time_point m_lastUpdate;

        Picture* m_picture{nullptr};
        PropertyList* m_properties{nullptr};
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_PREVIEW_VIEW_HPP
