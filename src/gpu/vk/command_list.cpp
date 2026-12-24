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
                case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
                    return {VK_PIPELINE_STAGE_2_COPY_BIT, forRead ? VK_ACCESS_2_TRANSFER_READ_BIT : VK_ACCESS_2_NONE};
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

    void CommandList::copyToBuffer(TextureHandle texture, const Buffer& buffer)
    {
        auto slot = m_impl->texturePool->get(texture);
        const vk::BufferSlot* bufferSlot = m_impl->bufferPool->get(buffer.impl().handle);

        if(!slot || !bufferSlot)
        {
            VLX_ERROR("Failed to find texture or buffer to copy");
            return;
        }

        if(vk::isDepthFormat(slot->format))
        {
            VLX_ERROR("Copying a depth texture to a buffer is not supported");
            return;
        }

        if(vk::getMipSize(slot->format, slot->extent, 0) > bufferSlot->size)
        {
            VLX_ERROR("Buffer is too small for the texture copy");
            return;
        }

        if(slot->layout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL)
        {
            const LayoutAccess src = getLayoutAccess(slot->layout, false);

            VkImageMemoryBarrier2 imageBarrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
            imageBarrier.srcStageMask = src.stage;
            imageBarrier.srcAccessMask = src.access;
            imageBarrier.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
            imageBarrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
            imageBarrier.oldLayout = slot->layout;
            imageBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            imageBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            imageBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            imageBarrier.image = slot->image;
            imageBarrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, slot->mipLevels, 0, 1};

            VkDependencyInfo imageDependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            imageDependency.imageMemoryBarrierCount = 1;
            imageDependency.pImageMemoryBarriers = &imageBarrier;

            vkCmdPipelineBarrier2(m_impl->commandBuffer, &imageDependency);

            slot->layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        }

        VkBufferImageCopy2 region{VK_STRUCTURE_TYPE_BUFFER_IMAGE_COPY_2};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {slot->extent.width, slot->extent.height, 1};

        VkCopyImageToBufferInfo2 copyInfo{VK_STRUCTURE_TYPE_COPY_IMAGE_TO_BUFFER_INFO_2};
        copyInfo.srcImage = slot->image;
        copyInfo.srcImageLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        copyInfo.dstBuffer = bufferSlot->buffer;
        copyInfo.regionCount = 1;
        copyInfo.pRegions = &region;

        vkCmdCopyImageToBuffer2(m_impl->commandBuffer, &copyInfo);

        VkBufferMemoryBarrier2 hostBarrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        hostBarrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        hostBarrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        hostBarrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        hostBarrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        hostBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        hostBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        hostBarrier.buffer = bufferSlot->buffer;
        hostBarrier.offset = 0;
        hostBarrier.size = VK_WHOLE_SIZE;

        VkDependencyInfo hostDependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        hostDependency.bufferMemoryBarrierCount = 1;
        hostDependency.pBufferMemoryBarriers = &hostBarrier;

        vkCmdPipelineBarrier2(m_impl->commandBuffer, &hostDependency);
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

    void CommandList::setViewport(const Rect2D& rect)
    {
        VkViewport viewport{};
        viewport.x = static_cast<float>(rect.x);
        viewport.y = static_cast<float>(rect.y);
        viewport.width = static_cast<float>(rect.width);
        viewport.height = static_cast<float>(rect.height);
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;

        vkCmdSetViewport(m_impl->commandBuffer, 0, 1, &viewport);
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

    bool CommandList::beginRendering(TextureHandle target, const std::optional<ClearColor>& clear, const DepthAttachment& depth)
    {
        if(!target.valid() && !depth.texture.valid())
        {
            VLX_ERROR("Not valid rendering target");
            return false;
        }

        auto texture = m_impl->texturePool->get(target);
        auto depthTexture = m_impl->texturePool->get(depth.texture);

        if(!depthTexture && depth.texture.valid())
        {
            VLX_ERROR("Depth texture was requested but failed to find");
            return false;
        }

        if(!texture && target.valid())
        {
            VLX_ERROR("Failed to find texture to start render");
            return false;
        }

        //TODO yeah this looks funny
        std::vector<VkImageMemoryBarrier2> barriers;

        if(texture)
        {
            VkImageMemoryBarrier2& barrier = barriers.emplace_back(VkImageMemoryBarrier2{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2});
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COPY_BIT;
            barrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
            barrier.dstAccessMask = clear
                                        ? VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT
                                        : VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
            barrier.oldLayout = clear ? VK_IMAGE_LAYOUT_UNDEFINED : texture->layout;
            barrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = texture->image;
            barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        }

        if(depthTexture)
        {
            VkImageMemoryBarrier2& barrier = barriers.emplace_back(VkImageMemoryBarrier2{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2});
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            barrier.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = depthTexture->image;
            barrier.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        }

        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dependency.imageMemoryBarrierCount = static_cast<uint32_t>(barriers.size());
        dependency.pImageMemoryBarriers = barriers.data();

        vkCmdPipelineBarrier2(m_impl->commandBuffer, &dependency);

        if(texture)
            texture->layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        if(depthTexture)
            depthTexture->layout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;

        const VkExtent2D extent = texture ? texture->extent : depthTexture->extent;

        VkRenderingAttachmentInfo colorAttachmentInfo{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        colorAttachmentInfo.imageView = texture ? texture->view : VK_NULL_HANDLE;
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
            .extent = extent
        };

        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = texture ? 1 : 0;
        renderingInfo.pColorAttachments = texture ? &colorAttachmentInfo : nullptr;
        renderingInfo.pDepthAttachment = nullptr;
        renderingInfo.pStencilAttachment = nullptr;

        //TODO make it better
        if(depthTexture)
        {
            depthAttachment.imageView = depthTexture->view;
            depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            depthAttachment.storeOp = depth.store ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
            depthAttachment.clearValue.depthStencil = {1.0f, 0};
            renderingInfo.pDepthAttachment = &depthAttachment;
        }

        vkCmdBeginRendering(m_impl->commandBuffer, &renderingInfo);

        m_impl->pipelineBound = false;

        VkViewport viewport{};
        viewport.x = 0.0f;
        viewport.y = 0.0f;
        viewport.width = static_cast<float>(extent.width);
        viewport.height = static_cast<float>(extent.height);
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;

        VkRect2D scissor{};
        scissor.extent = extent;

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