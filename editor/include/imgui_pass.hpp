#ifndef VLX_EDITOR_IMGUI_PASS_HPP
#define VLX_EDITOR_IMGUI_PASS_HPP

#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/device.hpp"
#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/gpu/texture.hpp"

#include <memory>
#include <vector>

struct ImDrawData;
struct ImTextureData;

namespace vlx::editor
{
    class ImguiPass
    {
    public:
        static std::unique_ptr<ImguiPass> create(gpu::Device& device, gpu::Format colorFormat);
        ~ImguiPass();
        ImguiPass(const ImguiPass&) = delete;
        ImguiPass& operator=(const ImguiPass&) = delete;

        void render(gpu::CommandList& commands, ImDrawData* drawData);

    private:
        ImguiPass(gpu::Device& device, gpu::GraphicsPipelineDesc pipelineDesc);

        void updateTexture(ImTextureData& texture);
        void destroyTexture(ImTextureData& texture);

        gpu::Device& m_device;
        gpu::GraphicsPipelineDesc m_pipelineDesc;
        std::vector<std::unique_ptr<gpu::Texture>> m_textures;
    };
} //namespace vlx::editor

#endif //VLX_EDITOR_IMGUI_PASS_HPP
