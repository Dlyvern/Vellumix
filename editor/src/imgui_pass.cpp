#include "imgui_pass.hpp"

#include "engine/shader_file.hpp"

#include "vellumix/core/log.hpp"

#include "imgui.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace vlx::editor
{
    namespace
    {
        constexpr int k_framesInFlight = 2;

        struct PushConstants
        {
            float scale[2];
            float translate[2];
            uint32_t textureIndex;
        };

        void resetRenderState(const ImDrawList*, const ImDrawCmd*)
        {

        }
    }

    std::unique_ptr<ImguiPass> ImguiPass::create(gpu::Device& device, gpu::Format colorFormat)
    {
        gpu::GraphicsPipelineDesc desc;
        desc.vertexShader = engine::loadSpirv(VLX_SHADER_DIR "/imgui.vert.spv");
        desc.fragmentShader = engine::loadSpirv(VLX_SHADER_DIR "/imgui.frag.spv");

        if(desc.vertexShader.empty() || desc.fragmentShader.empty())
            return nullptr;

        desc.colorFormat = colorFormat;
        desc.depthFormat = gpu::Format::Undefined;
        desc.cullMode = gpu::CullMode::None;
        desc.blendMode = gpu::BlendMode::Alpha;
        desc.depthTest = false;
        desc.depthWrite = false;
        desc.vertexStride = sizeof(ImDrawVert);
        desc.vertexAttributes =
        {
            {0, gpu::VertexFormat::Float2, offsetof(ImDrawVert, pos)},
            {1, gpu::VertexFormat::Float2, offsetof(ImDrawVert, uv)},
            {2, gpu::VertexFormat::UByte4Norm, offsetof(ImDrawVert, col)},
        };

        ImGuiIO& io = ImGui::GetIO();
        io.BackendRendererName = "vellumix";
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;

        ImGui::GetPlatformIO().DrawCallback_ResetRenderState = &resetRenderState;

        return std::unique_ptr<ImguiPass>(new ImguiPass(device, std::move(desc)));
    }

    ImguiPass::ImguiPass(gpu::Device& device, gpu::GraphicsPipelineDesc pipelineDesc) :
    m_device(device), m_pipelineDesc(std::move(pipelineDesc))
    {

    }

    ImguiPass::~ImguiPass()
    {
        for(ImTextureData* texture : ImGui::GetPlatformIO().Textures)
            if(texture->BackendUserData)
                destroyTexture(*texture);

        ImGuiIO& io = ImGui::GetIO();
        io.BackendRendererName = nullptr;
        io.BackendFlags &= ~(ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset);

        ImGui::GetPlatformIO().DrawCallback_ResetRenderState = nullptr;
    }

    void ImguiPass::render(gpu::CommandList& commands, ImDrawData* drawData)
    {
        if(!drawData)
            return;

        if(drawData->Textures)
            for(ImTextureData* texture : *drawData->Textures)
                if(texture->Status != ImTextureStatus_OK)
                    updateTexture(*texture);

        const float framebufferWidth = drawData->DisplaySize.x * drawData->FramebufferScale.x;
        const float framebufferHeight = drawData->DisplaySize.y * drawData->FramebufferScale.y;

        if(framebufferWidth <= 0.0f || framebufferHeight <= 0.0f || drawData->TotalVtxCount == 0)
            return;

        const uint64_t vertexSize = uint64_t(drawData->TotalVtxCount) * sizeof(ImDrawVert);
        const uint64_t indexSize = uint64_t(drawData->TotalIdxCount) * sizeof(ImDrawIdx);

        const gpu::FrameMemory vertices = commands.allocateFrameMemory(vertexSize);
        const gpu::FrameMemory indices = commands.allocateFrameMemory(indexSize);

        if(!vertices.valid() || !indices.valid())
            return;

        auto* vertexDst = static_cast<std::byte*>(vertices.data);
        auto* indexDst = static_cast<std::byte*>(indices.data);

        for(const ImDrawList* list : drawData->CmdLists)
        {
            const size_t listVertexSize = size_t(list->VtxBuffer.Size) * sizeof(ImDrawVert);
            const size_t listIndexSize = size_t(list->IdxBuffer.Size) * sizeof(ImDrawIdx);

            std::memcpy(vertexDst, list->VtxBuffer.Data, listVertexSize);
            std::memcpy(indexDst, list->IdxBuffer.Data, listIndexSize);

            vertexDst += listVertexSize;
            indexDst += listIndexSize;
        }

        const gpu::IndexType indexType = sizeof(ImDrawIdx) == 2 ? gpu::IndexType::Uint16 : gpu::IndexType::Uint32;

        PushConstants push{};
        push.scale[0] = 2.0f / drawData->DisplaySize.x;
        push.scale[1] = 2.0f / drawData->DisplaySize.y;
        push.translate[0] = -1.0f - drawData->DisplayPos.x * push.scale[0];
        push.translate[1] = -1.0f - drawData->DisplayPos.y * push.scale[1];

        auto bindState = [&]()
        {
            commands.bindPipeline(m_pipelineDesc);
            commands.bindVertexBuffer(vertices);
            commands.bindIndexBuffer(indices, indexType);
        };

        bindState();

        const ImVec2 clipOffset = drawData->DisplayPos;
        const ImVec2 clipScale = drawData->FramebufferScale;

        uint32_t globalVertexOffset = 0;
        uint32_t globalIndexOffset = 0;

        for(const ImDrawList* list : drawData->CmdLists)
        {
            for(const ImDrawCmd& command : list->CmdBuffer)
            {
                if(command.UserCallback)
                {
                    if(command.UserCallback == &resetRenderState)
                        bindState();
                    else
                        command.UserCallback(list, &command);

                    continue;
                }

                const float minX = std::max((command.ClipRect.x - clipOffset.x) * clipScale.x, 0.0f);
                const float minY = std::max((command.ClipRect.y - clipOffset.y) * clipScale.y, 0.0f);
                const float maxX = std::min((command.ClipRect.z - clipOffset.x) * clipScale.x, framebufferWidth);
                const float maxY = std::min((command.ClipRect.w - clipOffset.y) * clipScale.y, framebufferHeight);

                if(maxX <= minX || maxY <= minY)
                    continue;

                commands.setScissor({
                    static_cast<int32_t>(minX),
                    static_cast<int32_t>(minY),
                    static_cast<uint32_t>(maxX - minX),
                    static_cast<uint32_t>(maxY - minY)
                });

                const ImTextureID textureId = command.GetTexID();
                push.textureIndex = textureId == ImTextureID_Invalid ? 0 : static_cast<uint32_t>(textureId);
                commands.pushConstants(&push, sizeof(push));

                commands.drawIndexed(command.ElemCount, command.IdxOffset + globalIndexOffset,
                    static_cast<int32_t>(command.VtxOffset + globalVertexOffset));
            }

            globalVertexOffset += static_cast<uint32_t>(list->VtxBuffer.Size);
            globalIndexOffset += static_cast<uint32_t>(list->IdxBuffer.Size);
        }
    }

    void ImguiPass::updateTexture(ImTextureData& texture)
    {
        if(texture.Status == ImTextureStatus_WantCreate)
        {
            if(texture.Format != ImTextureFormat_RGBA32)
            {
                VLX_ERROR("ImGui texture format is not RGBA32");
                return;
            }

            gpu::TextureDesc desc;
            desc.format = gpu::Format::RGBA8Unorm;
            desc.extent = {static_cast<uint32_t>(texture.Width), static_cast<uint32_t>(texture.Height)};
            desc.usage = gpu::TextureUsage::Sampled;
            desc.data = texture.GetPixels();

            auto gpuTexture = gpu::Texture::create(m_device, desc);

            if(!gpuTexture)
            {
                VLX_ERROR("Failed to create ImGui texture {}x{}", texture.Width, texture.Height);
                return;
            }

            texture.SetTexID(static_cast<ImTextureID>(gpuTexture->getIndex()));
            texture.BackendUserData = gpuTexture.get();
            texture.SetStatus(ImTextureStatus_OK);

            m_textures.push_back(std::move(gpuTexture));
        }
        else if(texture.Status == ImTextureStatus_WantUpdates)
        {
            auto* gpuTexture = static_cast<gpu::Texture*>(texture.BackendUserData);

            if(gpuTexture && !gpuTexture->update(texture.GetPixels()))
                VLX_ERROR("Failed to update ImGui texture");

            texture.SetStatus(ImTextureStatus_OK);
        }
        else if(texture.Status == ImTextureStatus_WantDestroy && texture.UnusedFrames >= k_framesInFlight)
        {
            destroyTexture(texture);
        }
    }

    void ImguiPass::destroyTexture(ImTextureData& texture)
    {
        auto* gpuTexture = static_cast<gpu::Texture*>(texture.BackendUserData);

        if(gpuTexture)
        {
            std::erase_if(m_textures, [gpuTexture](const std::unique_ptr<gpu::Texture>& owned)
            {
                return owned.get() == gpuTexture;
            });
        }

        texture.SetTexID(ImTextureID_Invalid);
        texture.BackendUserData = nullptr;
        texture.SetStatus(ImTextureStatus_Destroyed);
    }

} //namespace vlx::editor
