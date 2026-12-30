#include "vellumix/gpu/command_list.hpp"
#include "command_list_impl.hpp"
#include "vellumix/core/log.hpp"
#include "vk/context.hpp"
#include "buffer_impl.hpp"
#include "vk_format.hpp"

#include <algorithm>
#include <vector>

namespace vlx::gpu
{
    static_assert(sizeof(DrawIndexedCommand) == sizeof(VkDrawIndexedIndirectCommand));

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
                    return {VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, forRead ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : VK_ACCESS_2_NONE};
                case VK_IMAGE_LAYOUT_GENERAL:
                    return {VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | (forRead ? VK_ACCESS_2_SHADER_STORAGE_READ_BIT : VK_ACCESS_2_NONE)};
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
                case TextureState::ComputeWrite: return VK_IMAGE_LAYOUT_GENERAL;
            }

            return VK_IMAGE_LAYOUT_UNDEFINED;
        }

        VkRect2D toVkRect(const Rect2D& rect)
        {
            VkRect2D result{};
            result.offset.x = std::max(rect.x, 0);
            result.offset.y = std::max(rect.y, 0);
            result.extent.width = rect.x < 0 ? rect.width - std::min(rect.width, static_cast<uint32_t>(-rect.x)) : rect.width;
            result.extent.height = rect.y < 0 ? rect.height - std::min(rect.height, static_cast<uint32_t>(-rect.y)) : rect.height;
            return result;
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

        if(slot->layout == newLayout && state != TextureState::ComputeWrite)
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

    void CommandList::transition(const Buffer& buffer, BufferState state)
    {
        vk::BufferSlot* slot = m_impl->bufferPool->get(buffer.impl().handle);

        if(!slot)
        {
            VLX_ERROR("Failed to find buffer to do transition");
            return;
        }

        if(m_impl->rendering)
        {
            VLX_ERROR("Buffer transitions are not allowed between beginRendering and endRendering");
            return;
        }

        if(slot->state == BufferState::Read && state == BufferState::Read)
            return;

        const VkPipelineStageFlags2 readStages = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;

        VkPipelineStageFlags2 srcStage = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        VkAccessFlags2 srcAccess = VK_ACCESS_2_MEMORY_WRITE_BIT;

        if(slot->state == BufferState::ComputeWrite)
        {
            srcStage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            srcAccess = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        }
        else if(slot->state == BufferState::Read)
        {
            srcStage = readStages;
            srcAccess = VK_ACCESS_2_NONE;
        }

        if(state == BufferState::ComputeWrite)
            m_impl->addBarrier(slot->buffer, srcStage, srcAccess, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
        else
            m_impl->addBarrier(slot->buffer, srcStage, srcAccess, readStages, VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT);

        slot->state = state;
    }

    void CommandList::Impl::addBarrier(VkBuffer buffer, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess)
    {
        VkBufferMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2};
        barrier.srcStageMask = srcStage;
        barrier.srcAccessMask = srcAccess;
        barrier.dstStageMask = dstStage;
        barrier.dstAccessMask = dstAccess;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.buffer = buffer;
        barrier.size = VK_WHOLE_SIZE;

        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dependency.bufferMemoryBarrierCount = 1;
        dependency.pBufferMemoryBarriers = &barrier;

        vkCmdPipelineBarrier2(commandBuffer, &dependency);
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

        m_impl->addBarrier(bufferSlot->buffer, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
    }

    void CommandList::copyToBuffer(const FrameMemory& memory, const Buffer& buffer)
    {
        const vk::BufferSlot* source = memory.valid() ? m_impl->bufferPool->get(memory.buffer) : nullptr;
        const vk::BufferSlot* target = m_impl->bufferPool->get(buffer.impl().handle);

        if(!source || !target || memory.size > target->size)
        {
            VLX_ERROR("Copying {} bytes of frame memory does not fit into the buffer", memory.size);
            return;
        }

        m_impl->addBarrier(source->buffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);

        const VkBufferCopy region{memory.offset, 0, memory.size};
        vkCmdCopyBuffer(m_impl->commandBuffer, source->buffer, target->buffer, 1, &region);

        m_impl->addBarrier(target->buffer, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
    }

    void CommandList::copyToBuffer(const Buffer& source, const Buffer& buffer, std::span<const BufferRegion> regions)
    {
        const vk::BufferSlot* sourceSlot = m_impl->bufferPool->get(source.impl().handle);
        const vk::BufferSlot* targetSlot = m_impl->bufferPool->get(buffer.impl().handle);

        if(regions.empty())
            return;

        if(!sourceSlot || !targetSlot || m_impl->rendering)
        {
            VLX_ERROR("Buffers can only be copied while they exist and outside of beginRendering and endRendering");
            return;
        }

        const uint64_t size = std::min(sourceSlot->size, targetSlot->size);
        std::vector<VkBufferCopy> copies;
        copies.reserve(regions.size());

        for(const BufferRegion& region : regions)
        {
            if(region.size == 0 || region.offset > size || region.size > size - region.offset)
            {
                VLX_ERROR("Copying {} bytes at {} does not fit into the buffers", region.size, region.offset);
                return;
            }

            copies.push_back({region.offset, region.offset, region.size});
        }

        constexpr VkPipelineStageFlags2 k_everything = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;

        m_impl->addBarrier(sourceSlot->buffer, k_everything, VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        m_impl->addBarrier(targetSlot->buffer, k_everything, VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);

        vkCmdCopyBuffer(m_impl->commandBuffer, sourceSlot->buffer, targetSlot->buffer, static_cast<uint32_t>(copies.size()), copies.data());

        m_impl->addBarrier(targetSlot->buffer, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT, k_everything, VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT);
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

    uint64_t CommandList::getFreeFrameMemory() const
    {
        return m_impl->frameMemoryCapacity - m_impl->frameMemoryOffset;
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
        const VkRect2D scissor = toVkRect(rect);

        vkCmdSetScissor(m_impl->commandBuffer, 0, 1,
            &scissor);
    }

    void CommandList::clearDepth(const Rect2D& rect)
    {
        VkClearAttachment attachment{};
        attachment.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        attachment.clearValue.depthStencil = {1.0f, 0};

        VkClearRect clearRect{};
        clearRect.rect = toVkRect(rect);
        clearRect.layerCount = 1;

        vkCmdClearAttachments(m_impl->commandBuffer, 1, &attachment, 1, &clearRect);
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

    void CommandList::setFrontFace(FrontFace frontFace)
    {
        vkCmdSetFrontFace(m_impl->commandBuffer, frontFace == FrontFace::Clockwise ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE);
    }

    void CommandList::setCullMode(CullMode cullMode)
    {
        vkCmdSetCullMode(m_impl->commandBuffer, vk::toVkCullMode(cullMode));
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
        if(m_impl->boundPipeline != Impl::BoundPipeline::Graphics)
            return;

        vkCmdDrawIndexed(m_impl->commandBuffer, indexCount, instanceCount, firstIndex, vertexOffset, firstInstance);
        ++m_impl->drawCalls;
    }

    void CommandList::drawIndexedIndirect(const Buffer& commands, uint64_t offset, uint32_t drawCount)
    {
        if(m_impl->boundPipeline != Impl::BoundPipeline::Graphics || drawCount == 0)
            return;

        const vk::BufferSlot* slot = m_impl->bufferPool->get(commands.impl().handle);

        if(!slot || offset % sizeof(uint32_t) != 0 || offset > slot->size || drawCount > (slot->size - offset) / sizeof(DrawIndexedCommand))
        {
            VLX_ERROR("{} indirect draws at offset {} do not fit into the buffer", drawCount, offset);
            return;
        }

        vkCmdDrawIndexedIndirect(m_impl->commandBuffer, slot->buffer, offset, drawCount, sizeof(DrawIndexedCommand));
        ++m_impl->drawCalls;
    }

    void CommandList::drawIndexedIndirectCount(const Buffer& commands, uint64_t offset, const Buffer& counts, uint64_t countOffset, uint32_t maxDrawCount)
    {
        if(m_impl->boundPipeline != Impl::BoundPipeline::Graphics || maxDrawCount == 0)
            return;

        const vk::BufferSlot* slot = m_impl->bufferPool->get(commands.impl().handle);
        const vk::BufferSlot* countSlot = m_impl->bufferPool->get(counts.impl().handle);

        if(!slot || offset % sizeof(uint32_t) != 0 || offset > slot->size || maxDrawCount > (slot->size - offset) / sizeof(DrawIndexedCommand))
        {
            VLX_ERROR("{} indirect draws at offset {} do not fit into the buffer", maxDrawCount, offset);
            return;
        }

        if(!countSlot || countOffset % sizeof(uint32_t) != 0 || countSlot->size < sizeof(uint32_t) || countOffset > countSlot->size - sizeof(uint32_t))
        {
            VLX_ERROR("The draw count at offset {} does not fit into the buffer", countOffset);
            return;
        }

        vkCmdDrawIndexedIndirectCount(m_impl->commandBuffer, slot->buffer, offset, countSlot->buffer, countOffset, maxDrawCount, sizeof(DrawIndexedCommand));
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
        m_impl->boundPipeline = pipeline ? Impl::BoundPipeline::Graphics : Impl::BoundPipeline::None;
        m_impl->pipelineLayout = pipeline ? pipeline->layout : VK_NULL_HANDLE;

        if(!pipeline)
            return;

        vkCmdBindPipeline(m_impl->commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->pipeline);
        ++m_impl->pipelineBinds;
        setCullMode(desc.cullMode);

        VkDescriptorSet set = m_impl->bindlessSet->getSet();

        vkCmdBindDescriptorSets(m_impl->commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
            pipeline->layout, 0, 1, &set, 0, nullptr);
    }

    void CommandList::bindPipeline(const ComputePipelineDesc& desc)
    {
        const vk::PipelineSlot* pipeline = m_impl->pipelinePool->getOrCreate(desc);
        m_impl->boundPipeline = pipeline ? Impl::BoundPipeline::Compute : Impl::BoundPipeline::None;
        m_impl->pipelineLayout = pipeline ? pipeline->layout : VK_NULL_HANDLE;

        if(!pipeline)
            return;

        vkCmdBindPipeline(m_impl->commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline->pipeline);
        ++m_impl->pipelineBinds;

        const VkDescriptorSet set = m_impl->bindlessSet->getSet();

        vkCmdBindDescriptorSets(m_impl->commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE,
            pipeline->layout, 0, 1, &set, 0, nullptr);
    }

    void CommandList::dispatch(uint32_t groupCountX, uint32_t groupCountY, uint32_t groupCountZ)
    {
        if(m_impl->boundPipeline != Impl::BoundPipeline::Compute)
            return;

        if(m_impl->rendering)
        {
            VLX_ERROR("dispatch is not allowed between beginRendering and endRendering");
            return;
        }

        vkCmdDispatch(m_impl->commandBuffer, groupCountX, groupCountY, groupCountZ);
    }

    void CommandList::dispatchIndirect(const Buffer& commands, uint64_t offset)
    {
        static_assert(sizeof(DispatchCommand) == sizeof(VkDispatchIndirectCommand), "DispatchCommand must match VkDispatchIndirectCommand");

        if(m_impl->boundPipeline != Impl::BoundPipeline::Compute)
            return;

        if(m_impl->rendering)
        {
            VLX_ERROR("dispatchIndirect is not allowed between beginRendering and endRendering");
            return;
        }

        const vk::BufferSlot* slot = m_impl->bufferPool->get(commands.impl().handle);

        if(!slot || offset % sizeof(uint32_t) != 0 || slot->size < sizeof(DispatchCommand) || offset > slot->size - sizeof(DispatchCommand))
        {
            VLX_ERROR("An indirect dispatch at offset {} does not fit into the buffer", offset);
            return;
        }

        vkCmdDispatchIndirect(m_impl->commandBuffer, slot->buffer, offset);
    }

    void CommandList::pushConstants(const void* data, uint32_t size)
    {
        if(m_impl->boundPipeline == Impl::BoundPipeline::None)
            return;

        if(size > vk::PipelineBuilder::k_pushConstantSize)
        {
            VLX_ERROR("Push constants too big: {} bytes, max is {}", size, vk::PipelineBuilder::k_pushConstantSize);
            return;
        }

        const VkShaderStageFlags stages = m_impl->boundPipeline == Impl::BoundPipeline::Compute ? VK_SHADER_STAGE_COMPUTE_BIT : VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

        vkCmdPushConstants(m_impl->commandBuffer, m_impl->pipelineLayout, stages, 0, size, data);
    }

    void CommandList::draw(uint32_t vertexCount)
    {
        if(m_impl->boundPipeline != Impl::BoundPipeline::Graphics)
            return;

        vkCmdDraw(m_impl->commandBuffer, vertexCount, 1, 0, 0);
        ++m_impl->drawCalls;
    }

    bool CommandList::beginRendering(TextureHandle target, const std::optional<ClearColor>& clear, const DepthAttachment& depth)
    {
        if(!target.valid())
            return beginRendering(std::span<const ColorAttachment>{}, depth);

        const ColorAttachment color{target, clear};

        return beginRendering(std::span<const ColorAttachment>(&color, 1), depth);
    }

    bool CommandList::beginRendering(std::span<const ColorAttachment> colors, const DepthAttachment& depth)
    {
        if(colors.empty() && !depth.texture.valid())
        {
            VLX_ERROR("Not valid rendering target");
            return false;
        }

        auto depthTexture = m_impl->texturePool->get(depth.texture);

        if(!depthTexture && depth.texture.valid())
        {
            VLX_ERROR("Depth texture was requested but failed to find");
            return false;
        }

        std::vector<vk::TextureSlot*> textures;

        for(const ColorAttachment& color : colors)
        {
            vk::TextureSlot* texture = m_impl->texturePool->get(color.texture);

            if(!texture)
            {
                VLX_ERROR("Failed to find texture to start render");
                return false;
            }

            if(!textures.empty() && (texture->extent.width != textures[0]->extent.width || texture->extent.height != textures[0]->extent.height))
            {
                VLX_ERROR("Color targets of one pass must have the same size");
                return false;
            }

            textures.push_back(texture);
        }

        //TODO yeah this looks funny
        std::vector<VkImageMemoryBarrier2> barriers;

        for(size_t i = 0; i < textures.size(); ++i)
        {
            const std::optional<ClearColor>& clear = colors[i].clear;
            vk::TextureSlot* texture = textures[i];
            const LayoutAccess lastUse = getLayoutAccess(texture->layout, false);

            VkImageMemoryBarrier2& barrier = barriers.emplace_back(VkImageMemoryBarrier2{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2});
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COPY_BIT | lastUse.stage;
            barrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | lastUse.access;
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
            const LayoutAccess lastUse = getLayoutAccess(depthTexture->layout, false);

            VkImageMemoryBarrier2& barrier = barriers.emplace_back(VkImageMemoryBarrier2{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2});
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | lastUse.stage;
            barrier.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | lastUse.access;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            barrier.oldLayout = depth.keep ? depthTexture->layout : VK_IMAGE_LAYOUT_UNDEFINED;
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

        if(depthTexture)
            depthTexture->layout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;

        const VkExtent2D extent = !textures.empty() ? textures[0]->extent : depthTexture->extent;

        std::vector<VkRenderingAttachmentInfo> colorAttachments;

        for(size_t i = 0; i < textures.size(); ++i)
        {
            const std::optional<ClearColor>& clear = colors[i].clear;
            textures[i]->layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

            VkRenderingAttachmentInfo& colorAttachmentInfo = colorAttachments.emplace_back(VkRenderingAttachmentInfo{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO});
            colorAttachmentInfo.imageView = textures[i]->view;
            colorAttachmentInfo.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            colorAttachmentInfo.resolveMode = VK_RESOLVE_MODE_NONE;
            colorAttachmentInfo.resolveImageView = VK_NULL_HANDLE;
            colorAttachmentInfo.resolveImageLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            colorAttachmentInfo.loadOp = clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
            colorAttachmentInfo.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

            if(clear)
                colorAttachmentInfo.clearValue.color = {{clear->r, clear->g, clear->b, clear->a}};
        }

        VkRenderingAttachmentInfo depthAttachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};

        VkRenderingInfo renderingInfo{VK_STRUCTURE_TYPE_RENDERING_INFO};
        renderingInfo.renderArea = {
            .offset = {0, 0},
            .extent = extent
        };

        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = static_cast<uint32_t>(colorAttachments.size());
        renderingInfo.pColorAttachments = colorAttachments.data();
        renderingInfo.pDepthAttachment = nullptr;
        renderingInfo.pStencilAttachment = nullptr;

        //TODO make it better
        if(depthTexture)
        {
            depthAttachment.imageView = depthTexture->view;
            depthAttachment.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            depthAttachment.loadOp = depth.keep ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_CLEAR;
            depthAttachment.storeOp = depth.store ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
            depthAttachment.clearValue.depthStencil = {1.0f, 0};
            renderingInfo.pDepthAttachment = &depthAttachment;
        }

        vkCmdBeginRendering(m_impl->commandBuffer, &renderingInfo);

        m_impl->boundPipeline = Impl::BoundPipeline::None;
        m_impl->rendering = true;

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

        setFrontFace(FrontFace::CounterClockwise);

        return true;
    }

    void CommandList::endRendering()
    {
        vkCmdEndRendering(m_impl->commandBuffer);
        m_impl->rendering = false;
    }

    void CommandList::beginGpuZone(std::string_view name, uint64_t work)
    {
        Impl& impl = *m_impl;

        if(vkCmdBeginDebugUtilsLabelEXT)
        {
            impl.labelName.assign(name);

            VkDebugUtilsLabelEXT label{VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT};
            label.pLabelName = impl.labelName.c_str();

            vkCmdBeginDebugUtilsLabelEXT(impl.commandBuffer, &label);
        }

        if(!impl.queryPool)
        {
            impl.zoneStack.push_back(Impl::k_skippedZone);
            return;
        }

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
        zone.work = work;

        vkCmdWriteTimestamp2(impl.commandBuffer, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, impl.queryPool, zone.beginQuery);

        impl.zoneStack.push_back(impl.zoneCount++);
    }

    void CommandList::endGpuZone()
    {
        Impl& impl = *m_impl;

        if(impl.zoneStack.empty())
        {
            VLX_ERROR("endGpuZone without beginGpuZone");
            return;
        }

        const uint32_t index = impl.zoneStack.back();
        impl.zoneStack.pop_back();

        if(index != Impl::k_skippedZone)
            vkCmdWriteTimestamp2(impl.commandBuffer, VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, impl.queryPool, impl.zones[index].endQuery);

        if(vkCmdEndDebugUtilsLabelEXT)
            vkCmdEndDebugUtilsLabelEXT(impl.commandBuffer);
    }

    const GpuZoneStats* CommandList::findFinishedZone(std::string_view name) const
    {
        const std::vector<GpuZoneStats>& zones = m_impl->finishedZones;
        const auto zone = std::ranges::find(zones, name, &GpuZoneStats::name);
        return zone == zones.end() ? nullptr : &*zone;
    }

    float CommandList::getFinishedFrameMs() const
    {
        return m_impl->finishedFrameMs;
    }

    GpuZone::GpuZone(CommandList& commands, std::string_view name, uint64_t work) : m_commands(commands)
    {
        m_commands.beginGpuZone(name, work);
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