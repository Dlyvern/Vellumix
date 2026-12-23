#include "vellumix/gpu/command_list.hpp"
#include "command_list_impl.hpp"
#include "vellumix/core/log.hpp"
#include "vk/context.hpp"
#include "buffer_impl.hpp"
#include "vk_format.hpp"

#include <algorithm>

namespace vlx::gpu
{
    namespace
    {
        struct LayoutAccess
        {
            VkPipelineStageFlags2 stage{VK_PIPELINE_STAGE_2_NONE};
            VkAccessFlags2 access{VK_ACCESS_2_NONE};
        };

        LayoutAccess getLayoutAccess(VkImageLayout layout, bool forRead)
        {
            switch(layout)
            {
                case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
                    return {VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT};
                case VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL:
                    return {VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT};
                case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
                    return {VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, forRead ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : VK_ACCESS_2_NONE};
                default:
                    return {};
            }
        }

        VkImageLayout toVkLayout(TextureState state)
        {
            switch(state)
            {
                case TextureState::ColorTarget: return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                case TextureState::DepthTarget: return VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
                case TextureState::Sampled: return VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            }

            return VK_IMAGE_LAYOUT_UNDEFINED;
        }
    } //namespace

    CommandList::Impl& CommandList::impl()
    {
        return *m_impl;
    }

    void CommandList::transition(TextureHandle texture, TextureState state)
    {
        auto slot = m_impl->texturePool->get(texture);

        if(!slot)
        {
            VLX_ERROR("Failed to find texture to do transition");
            return;
        }

        const VkImageLayout newLayout = toVkLayout(state);

        if(newLayout == VK_IMAGE_LAYOUT_UNDEFINED)
        {
            VLX_ERROR("Invalid texture state");
            return;
        }

        if(slot->layout == newLayout)
            return;

        const LayoutAccess src = getLayoutAccess(slot->layout, false);
        const LayoutAccess dst = getLayoutAccess(newLayout, true);
        const VkImageAspectFlags aspect = vk::isDepthFormat(slot->format) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;

        VkImageMemoryBarrier2 transitionBarrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        transitionBarrier.srcStageMask = src.stage;
        transitionBarrier.srcAccessMask = src.access;
        transitionBarrier.dstStageMask = dst.stage;
        transitionBarrier.dstAccessMask = dst.access;
        transitionBarrier.oldLayout = slot->layout;
        transitionBarrier.newLayout = newLayout;
        transitionBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        transitionBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        transitionBarrier.image = slot->image;
        transitionBarrier.subresourceRange = {aspect, 0, slot->mipLevels, 0, 1};

        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dependency.imageMemoryBarrierCount = 1;
        dependency.pImageMemoryBarriers = &transitionBarrier;

        vkCmdPipelineBarrier2(m_impl->commandBuffer, &dependency);

        slot->layout = newLayout;
    }

    FrameMemory CommandList::allocateFrameMemory(uint64_t size, uint64_t alignment)
    {
        if(size == 0 || !m_impl->frameMemoryData)
            return {};

        alignment = std::max<uint64_t>(alignment, 1);

        const uint64_t aligned = (m_impl->frameMemoryOffset + alignment - 1) / alignment * alignment;

        if(aligned > m_impl->frameMemoryCapacity || size > m_impl->frameMemoryCapacity - aligned)
        {
            VLX_ERROR("Frame memory is full: asked {} bytes, {} of {} used", size, m_impl->frameMemoryOffset, m_impl->frameMemoryCapacity);
            return {};
        }

        m_impl->frameMemoryOffset = aligned + size;

        FrameMemory memory;
        memory.data = m_impl->frameMemoryData + aligned;
        memory.size = size;
        memory.buffer = m_impl->frameMemory;
        memory.offset = aligned;
        memory.deviceAddress = m_impl->frameMemoryAddress + aligned;

        return memory;
    }

    void CommandList::bindVertexBuffer(const FrameMemory& memory)
    {
        auto bufferSlot = memory.valid() ? m_impl->bufferPool->get(memory.buffer) : nullptr;

        if(!bufferSlot)
        {
            VLX_ERROR("Binding invalid frame memory as vertex buffer");
            return;
        }

        VkDeviceSize offset = memory.offset;

        vkCmdBindVertexBuffers(m_impl->commandBuffer, 0, 1, &bufferSlot->buffer, &offset);
    }

    void CommandList::bindIndexBuffer(const FrameMemory& memory, IndexType type)
    {
        auto bufferSlot = memory.valid() ? m_impl->bufferPool->get(memory.buffer) : nullptr;

        if(!bufferSlot)
        {
            VLX_ERROR("Binding invalid frame memory as index buffer");
            return;
        }

        VkIndexType indexType = type == IndexType::Uint16 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32;

        vkCmdBindIndexBuffer(m_impl->commandBuffer, bufferSlot->buffer, memory.offset, indexType);
    }

    void CommandList::setScissor(const Rect2D& rect)
    {
        VkRect2D scissor{};
        scissor.offset.x = std::max(rect.x, 0);
        scissor.offset.y = std::max(rect.y, 0);
        scissor.extent.width = rect.x < 0 ? rect.width - std::min(rect.width, static_cast<uint32_t>(-rect.x)) : rect.width;
        scissor.extent.height = rect.y < 0 ? rect.height - std::min(rect.height, static_cast<uint32_t>(-rect.y)) : rect.height;

        vkCmdSetScissor(m_impl->commandBuffer, 0, 1,
            &scissor);
    }

    void CommandList::bindVertexBuffer(const Buffer& buffer)
    {
        auto bufferSlot = m_impl->bufferPool->get(buffer.impl().handle);

        if(!bufferSlot)
            return;

        VkBuffer vertexBuffers[] = {bufferSlot->buffer};
        VkDeviceSize offsets[] = {0};

        vkCmdBindVertexBuffers(m_impl->commandBuffer, 0, 1, vertexBuffers, offsets);
    }

    void CommandList::drawIndexed(uint32_t indexCount, uint32_t firstIndex, int32_t vertexOffset, uint32_t instanceCount, uint32_t firstInstance)
    {
        if(!m_impl->pipelineBound)
            return;

        vkCmdDrawIndexed(m_impl->commandBuffer, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
        ++m_impl->drawCalls;
    }

    void CommandList::bindIndexBuffer(const Buffer& buffer, IndexType indexType)
    {
        auto bufferSlot = m_impl->bufferPool->get(buffer.impl().handle);

        if(!bufferSlot)
            return;

        VkIndexType index = indexType == IndexType::Uint16 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32;

        vkCmdBindIndexBuffer(m_impl->commandBuffer, bufferSlot->buffer, 0, index);
    }

    void CommandList::bindPipeline(const GraphicsPipelineDesc& desc)
    {
        auto pipeline = m_impl->pipelinePool->getOrCreate(desc);
        m_impl->pipelineBound = pipeline != nullptr;
        m_impl->pipelineLayout = pipeline ? pipeline->layout : VK_NULL_HANDLE;

        if(!pipeline)
            return;

        vkCmdBindPipeline(m_impl->commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->pipeline);
        ++m_impl->pipelineBinds;

        VkDescriptorSet set = m_impl->bindlessSet->getSet();

        vkCmdBindDescriptorSets(m_impl->commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
            pipeline->layout, 0, 1, &set, 0, nullptr);
    }

    void CommandList::pushConstants(const void* data, uint32_t size)
    {
        if(!m_impl->pipelineBound)
            return;

        if(size > 128)
        {
            VLX_ERROR("Push constants too big: {} bytes, max is 128", size);
            return;
        }

        vkCmdPushConstants(m_impl->commandBuffer, m_impl->pipelineLayout,
            VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, size, data);
    }

    void CommandList::draw(uint32_t vertexCount)
    {
        if(!m_impl->pipelineBound)
            return;

        vkCmdDraw(m_impl->commandBuffer, vertexCount, 1, 0, 0);
        ++m_impl->drawCalls;
    }

    bool CommandList::beginRendering(TextureHandle target, const std::optional<ClearColor>& clear, TextureHandle depth)
    {
        if(!target.valid())
        {
            VLX_ERROR("Not valid rendering target");
            return false;
        }

        auto texture = m_impl->texturePool->get(target);
        auto depthTexture = m_impl->texturePool->get(depth);

        if(!depthTexture && depth.valid())
        {
            VLX_ERROR("Depth texture was requested but failed to find");
            return false;
        }

        if(!texture)
        {
            VLX_ERROR("Failed to find texture to start render");
            return false;
        }

        //TODO yeah this looks funny
        std::vector<VkImageMemoryBarrier2> barriers(depthTexture ? 2 : 1);

        barriers[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        barriers[0].srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        barriers[0].srcAccessMask = clear ? 0 : VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        barriers[0].dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        barriers[0].dstAccessMask = clear
                                        ? VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT
                                        : VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        barriers[0].oldLayout = clear ? VK_IMAGE_LAYOUT_UNDEFINED : texture->layout;
        barriers[0].newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        barriers[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barriers[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barriers[0].image = texture->image;
        barriers[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

        if(depthTexture)
        {
            barriers[1].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            barriers[1].srcStageMask = VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            barriers[1].srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            barriers[1].dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            barriers[1].dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            barriers[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            barriers[1].newLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            barriers[1].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barriers[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barriers[1].image = depthTexture->image;
            barriers[1].subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        }

        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dependency.imageMemoryBarrierCount = barriers.size();
        dependency.pImageMemoryBarriers = barriers.data();

        vkCmdPipelineBarrier2(m_impl->commandBuffer, &dependency);
        
        texture->layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        if(depthTexture)
            depthTexture->layout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;

        VkRenderingAttachmentInfo colorAttachmentInfo{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        colorAttachmentInfo.imageView = texture->view;
        colorAttachmentInfo.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachmentInfo.resolveMode = VK_RESOLVE_MODE_NONE;
        colorAttachmentInfo.resolveImageView = VK_NULL_HANDLE;
        colorAttachmentInfo.resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        colorAttachmentInfo.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        colorAttachmentInfo.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

        if(clear)
            colorAttachmentInfo.clearValue.color = {{clear->r, clear->g, clear->b, clear->a}};

        VkRenderingAttachmentInfo depthAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};

        VkRenderingInfo renderingInfo{VK_STRUCTURE_TYPE_RENDERING_INFO};
        renderingInfo.renderArea = {
            .offset = {0, 0},
            .extent = texture->extent
        };

        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachments = &colorAttachmentInfo;
        renderingInfo.pDepthAttachment = nullptr;
        renderingInfo.pStencilAttachment = nullptr;

        //TODO make it better
        if(depthTexture)
        {
            depthAttachment.imageView = depthTexture->view;
            depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            depthAttachment.clearValue.depthStencil = {1.0f, 0};
            renderingInfo.pDepthAttachment = &depthAttachment;
        }

        vkCmdBeginRendering(m_impl->commandBuffer, &renderingInfo);

        m_impl->pipelineBound = false;

        VkViewport viewport{};
        viewport.x = 0.0f;
        viewport.y = 0.0f;
        viewport.width = static_cast<float>(texture->extent.width);
        viewport.height = static_cast<float>(texture->extent.height);
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;

        VkRect2D scissor{};
        scissor.extent = texture->extent;

        vkCmdSetViewport(m_impl->commandBuffer, 0, 1, &viewport);

        vkCmdSetScissor(m_impl->commandBuffer, 0, 1, &scissor);

        return true;
    }

    void CommandList::endRendering()
    {
        vkCmdEndRendering(m_impl->commandBuffer);
    }

    void CommandList::beginGpuZone(std::string_view name)
    {
        Impl& impl = *m_impl;

        if(!impl.queryPool)
            return;

        if(impl.queryCount + 2 > impl.queryCapacity)
        {
            if(!impl.zoneOverflowReported)
            {
                VLX_WARN("Too many GPU zones in one frame (max {}), extra zones are skipped", (impl.queryCapacity - Impl::k_firstZoneQuery) / 2);
                impl.zoneOverflowReported = true;
            }

            impl.zoneStack.push_back(Impl::k_skippedZone);
            return;
        }

        if(impl.zoneCount == impl.zones.size())
            impl.zones.emplace_back();

        Impl::ZoneRecord& zone = impl.zones[impl.zoneCount];
        zone.name.assign(name);
        zone.depth = static_cast<uint32_t>(impl.zoneStack.size());
        zone.beginQuery = impl.queryCount++;
        zone.endQuery = impl.queryCount++;

        vkCmdWriteTimestamp2(impl.commandBuffer, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, impl.queryPool, zone.beginQuery);

        impl.zoneStack.push_back(impl.zoneCount++);
    }

    void CommandList::endGpuZone()
    {
        Impl& impl = *m_impl;

        if(!impl.queryPool)
            return;

        if(impl.zoneStack.empty())
        {
            VLX_ERROR("endGpuZone without beginGpuZone");
            return;
        }

        const uint32_t index = impl.zoneStack.back();
        impl.zoneStack.pop_back();

        if(index == Impl::k_skippedZone)
            return;

        vkCmdWriteTimestamp2(impl.commandBuffer, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, impl.queryPool, impl.zones[index].endQuery);
    }

    GpuZone::GpuZone(CommandList& commands, std::string_view name) : m_commands(commands)
    {
        m_commands.beginGpuZone(name);
    }

    GpuZone::~GpuZone()
    {
        m_commands.endGpuZone();
    }

    CommandList::~CommandList() = default;

    CommandList::CommandList(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
    {

    }

} //namespace vlx::gpu