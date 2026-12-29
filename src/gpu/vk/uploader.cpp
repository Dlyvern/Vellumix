#include "uploader.hpp"

#include "vk_errors.hpp"
#include "vk_format.hpp"

#include "vellumix/core/log.hpp"

#include <algorithm>
#include <cstring>

namespace vlx::gpu::vk
{
    namespace
    {
        void recordBarrier(VkCommandBuffer commands, const VkImageMemoryBarrier2& barrier)
        {
            VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dependency.imageMemoryBarrierCount = 1;
            dependency.pImageMemoryBarriers = &barrier;
            vkCmdPipelineBarrier2(commands, &dependency);
        }

        void recordBarrier(VkCommandBuffer commands, const VkMemoryBarrier2& barrier)
        {
            VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dependency.memoryBarrierCount = 1;
            dependency.pMemoryBarriers = &barrier;
            vkCmdPipelineBarrier2(commands, &dependency);
        }
    } //namespace

    std::unique_ptr<Uploader> Uploader::create(Context& context)
    {
        auto uploader = std::unique_ptr<Uploader>(new Uploader(context));
        return uploader->init() ? std::move(uploader) : nullptr;
    }

    Uploader::Uploader(Context& context) : m_context(context)
    {
        m_batches.reserve(k_maxBatches);
    }

    Uploader::~Uploader()
    {
        wait(m_submitted);

        for(Batch& batch : m_batches)
            destroyBatch(batch);

        if(m_timeline)
            vkDestroySemaphore(m_context.getDevice(), m_timeline, nullptr);
    }

    std::optional<uint64_t> Uploader::uploadTexture(const TextureUpload& upload)
    {
        const FormatBlock block = getFormatBlock(upload.format);

        if(block.bytes == 0)
        {
            VLX_ERROR("Can not upload a texture with an unknown format");
            return std::nullopt;
        }

        Batch* batch = prepare(0);

        if(!batch)
            return std::nullopt;

        VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        barrier.srcStageMask = upload.layout == VK_IMAGE_LAYOUT_UNDEFINED ? VK_PIPELINE_STAGE_2_NONE : VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        barrier.srcAccessMask = 0;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        barrier.oldLayout = upload.layout;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = upload.image;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, upload.mipLevels, 0, 1};

        if(upload.firstByte == 0)
            recordBarrier(batch->commands, barrier);

        const auto* source = static_cast<const std::byte*>(upload.data);
        const uint64_t size = getTextureSize(upload.format, upload.extent, upload.mipLevels);
        const uint64_t end = upload.firstByte + std::min(upload.byteCount, size - upload.firstByte);
        uint64_t position = upload.firstByte;
        uint64_t levelStart = 0;

        for(uint32_t level = 0; level < upload.mipLevels; ++level)
        {
            const VkExtent2D mip = getMipExtent(upload.extent, level);
            const uint32_t rows = (mip.height + block.height - 1) / block.height;
            const uint64_t levelSize = getMipSize(upload.format, upload.extent, level);
            const uint64_t rowSize = levelSize / rows;

            while(position < end && position < levelStart + levelSize)
            {
                batch = prepare(rowSize);

                if(!batch)
                {
                    waitForAll();
                    return std::nullopt;
                }

                const uint32_t row = static_cast<uint32_t>((position - levelStart) / rowSize);
                const uint64_t fittingRows = (k_batchSize - batch->used) / rowSize;
                const uint64_t wantedRows = (end - position + rowSize - 1) / rowSize;
                const uint32_t count = static_cast<uint32_t>(std::min({uint64_t(rows - row), fittingRows, wantedRows}));
                const uint32_t top = row * block.height;

                VkBufferImageCopy region{};
                region.bufferOffset = batch->used;
                region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1};
                region.imageOffset = {0, static_cast<int32_t>(top), 0};
                region.imageExtent = {mip.width, std::min(count * block.height, mip.height - top), 1};

                vkCmdCopyBufferToImage(batch->commands, batch->staging, upload.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

                write(*batch, source + position, count * rowSize);
                position += count * rowSize;
            }

            levelStart += levelSize;
        }

        if(position < size)
            return position;

        barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        recordBarrier(batch->commands, barrier);

        return position;
    }

    bool Uploader::uploadBuffer(VkBuffer buffer, uint64_t offset, const void* data, uint64_t size)
    {
        const auto* source = static_cast<const std::byte*>(data);
        uint64_t copied = 0;

        while(copied < size)
        {
            Batch* batch = prepare(1);

            if(!batch)
            {
                waitForAll();
                return false;
            }

            const uint64_t count = std::min(size - copied, k_batchSize - batch->used);
            const VkBufferCopy region{batch->used, offset + copied, count};

            vkCmdCopyBuffer(batch->commands, batch->staging, buffer, 1, &region);

            write(*batch, source + copied, count);
            batch->copiesBuffers = true;
            copied += count;
        }

        return true;
    }

    void Uploader::reserveRoom()
    {
        for(size_t count = m_batches.size(); count < k_maxBatches; ++count)
        {
            if(!createBatch())
                return;
        }
    }

    uint64_t Uploader::getRoom()
    {
        constexpr uint64_t k_usable = k_batchSize - k_largestRow;

        if(!readProgress())
            return 0;

        uint64_t room = (k_maxBatches - m_batches.size()) * k_usable;

        for(const Batch& batch : m_batches)
        {
            if(&batch == m_recording)
                room += k_usable - std::min(batch.used, k_usable);
            else if(batch.ticket <= m_completed)
                room += k_usable;
        }

        return room;
    }

    bool Uploader::flush()
    {
        if(!m_recording)
            return true;

        Batch& batch = *m_recording;
        m_recording = nullptr;

        if(batch.copiesBuffers)
        {
            VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
            barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT;

            recordBarrier(batch.commands, barrier);
        }

        if(VkResult result = vkEndCommandBuffer(batch.commands); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to end upload command buffer: {}", vkResultToString(result));
            return false;
        }

        if(VkResult result = vmaFlushAllocation(m_context.getAllocator(), batch.allocation, 0, batch.used); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to flush staging memory: {}", vkResultToString(result));
            return false;
        }

        VkCommandBufferSubmitInfo commandInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO};
        commandInfo.commandBuffer = batch.commands;

        VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO};
        signal.semaphore = m_timeline;
        signal.value = m_submitted + 1;
        signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;

        VkSubmitInfo2 submitInfo{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
        submitInfo.commandBufferInfoCount = 1;
        submitInfo.pCommandBufferInfos = &commandInfo;
        submitInfo.signalSemaphoreInfoCount = 1;
        submitInfo.pSignalSemaphoreInfos = &signal;

        if(VkResult result = vkQueueSubmit2(m_context.getQueue(), 1, &submitInfo, VK_NULL_HANDLE); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to submit uploads: {}", vkResultToString(result));
            return false;
        }

        batch.ticket = ++m_submitted;
        return true;
    }

    void Uploader::wait(UploadTicket ticket)
    {
        if(ticket > m_submitted)
            flush();

        if(ticket <= m_completed || ticket > m_submitted)
            return;

        VkSemaphoreWaitInfo waitInfo{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
        waitInfo.semaphoreCount = 1;
        waitInfo.pSemaphores = &m_timeline;
        waitInfo.pValues = &ticket;

        if(VkResult result = vkWaitSemaphores(m_context.getDevice(), &waitInfo, UINT64_MAX); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to wait for uploads: {}", vkResultToString(result));
            return;
        }

        m_completed = ticket;
    }

    void Uploader::waitForAll()
    {
        flush();
        wait(m_submitted);
    }

    bool Uploader::init()
    {
        VkSemaphoreTypeCreateInfo typeCI{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
        typeCI.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;

        VkSemaphoreCreateInfo semaphoreCI{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        semaphoreCI.pNext = &typeCI;

        if(VkResult result = vkCreateSemaphore(m_context.getDevice(), &semaphoreCI, nullptr, &m_timeline); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to create upload semaphore: {}", vkResultToString(result));
            m_timeline = VK_NULL_HANDLE;
            return false;
        }

        return true;
    }

    bool Uploader::createBatch()
    {
        VkDevice device = m_context.getDevice();
        Batch batch;

        VkCommandPoolCreateInfo poolCI{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        poolCI.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        poolCI.queueFamilyIndex = m_context.getQueueFamily();

        if(VkResult result = vkCreateCommandPool(device, &poolCI, nullptr, &batch.pool); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to create upload command pool: {}", vkResultToString(result));
            return false;
        }

        VkCommandBufferAllocateInfo allocateInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        allocateInfo.commandPool = batch.pool;
        allocateInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocateInfo.commandBufferCount = 1;

        if(VkResult result = vkAllocateCommandBuffers(device, &allocateInfo, &batch.commands); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to allocate upload command buffer: {}", vkResultToString(result));
            destroyBatch(batch);
            return false;
        }

        VkBufferCreateInfo bufferCI{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bufferCI.size = k_batchSize;
        bufferCI.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        bufferCI.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VmaAllocationCreateInfo allocationCI{};
        allocationCI.usage = VMA_MEMORY_USAGE_AUTO;
        allocationCI.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;

        VmaAllocationInfo allocationInfo{};

        if(VkResult result = vmaCreateBuffer(m_context.getAllocator(), &bufferCI, &allocationCI, &batch.staging, &batch.allocation, &allocationInfo); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to create staging buffer: {}", vkResultToString(result));
            destroyBatch(batch);
            return false;
        }

        batch.mapped = static_cast<std::byte*>(allocationInfo.pMappedData);
        m_batches.push_back(batch);
        return true;
    }

    void Uploader::destroyBatch(Batch& batch)
    {
        if(batch.staging)
            vmaDestroyBuffer(m_context.getAllocator(), batch.staging, batch.allocation);

        if(batch.pool)
            vkDestroyCommandPool(m_context.getDevice(), batch.pool, nullptr);

        batch = {};
    }

    bool Uploader::readProgress()
    {
        if(VkResult result = vkGetSemaphoreCounterValue(m_context.getDevice(), m_timeline, &m_completed); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to read upload progress: {}", vkResultToString(result));
            return false;
        }

        return true;
    }

    Uploader::Batch* Uploader::findFreeBatch()
    {
        if(!readProgress())
            return nullptr;

        for(Batch& batch : m_batches)
            if(batch.ticket <= m_completed)
                return &batch;

        if(m_batches.size() < k_maxBatches && createBatch())
            return &m_batches.back();

        const auto oldest = std::min_element(m_batches.begin(), m_batches.end(), [](const Batch& a, const Batch& b)
        {
            return a.ticket < b.ticket;
        });

        if(oldest == m_batches.end())
            return nullptr;

        wait(oldest->ticket);
        return oldest->ticket <= m_completed ? &*oldest : nullptr;
    }

    Uploader::Batch* Uploader::beginBatch()
    {
        Batch* batch = findFreeBatch();

        if(!batch)
            return nullptr;

        if(VkResult result = vkResetCommandPool(m_context.getDevice(), batch->pool, 0); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to reset upload command pool: {}", vkResultToString(result));
            return nullptr;
        }

        VkCommandBufferBeginInfo beginInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

        if(VkResult result = vkBeginCommandBuffer(batch->commands, &beginInfo); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to begin upload command buffer: {}", vkResultToString(result));
            return nullptr;
        }

        batch->used = 0;
        batch->copiesBuffers = false;
        return batch;
    }

    Uploader::Batch* Uploader::prepare(uint64_t size)
    {
        if(m_recording && k_batchSize - m_recording->used < size && !flush())
            return nullptr;

        if(!m_recording)
            m_recording = beginBatch();

        return m_recording;
    }

    void Uploader::write(Batch& batch, const std::byte* source, uint64_t size)
    {
        std::memcpy(batch.mapped + batch.used, source, size);
        batch.used = (batch.used + size + k_copyAlignment - 1) / k_copyAlignment * k_copyAlignment;
    }
} //namespace vlx::gpu::vk
