#ifndef VLX_GPU_VK_UPLOADER_HPP
#define VLX_GPU_VK_UPLOADER_HPP

#include "context.hpp"

#include "volk.h"
#include "vk_mem_alloc.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace vlx::gpu::vk
{
    using UploadTicket = uint64_t;

    struct TextureUpload
    {
        VkImage image{VK_NULL_HANDLE};
        VkFormat format{VK_FORMAT_UNDEFINED};
        VkExtent2D extent{};
        uint32_t mipLevels{1};
        VkImageLayout layout{VK_IMAGE_LAYOUT_UNDEFINED};
        const void* data{nullptr};
    };

    class Uploader
    {
    public:
        static std::unique_ptr<Uploader> create(Context& context);
        ~Uploader();
        Uploader(const Uploader&) = delete;
        Uploader& operator=(const Uploader&) = delete;

        UploadTicket uploadTexture(const TextureUpload& upload);
        UploadTicket uploadBuffer(VkBuffer buffer, uint64_t offset, const void* data, uint64_t size);

        bool flush();
        void wait(UploadTicket ticket);

    private:
        static constexpr uint64_t k_batchSize = 8 * 1024 * 1024;
        static constexpr uint64_t k_copyAlignment = 16;
        static constexpr size_t k_maxBatches = 4;

        struct Batch
        {
            VkCommandPool pool{VK_NULL_HANDLE};
            VkCommandBuffer commands{VK_NULL_HANDLE};
            VkBuffer staging{VK_NULL_HANDLE};
            VmaAllocation allocation{VK_NULL_HANDLE};
            std::byte* mapped{nullptr};
            uint64_t used{0};
            UploadTicket ticket{0};
            bool copiesBuffers{false};
        };

        explicit Uploader(Context& context);

        bool init();
        bool createBatch();
        void destroyBatch(Batch& batch);

        Batch* findFreeBatch();
        Batch* beginBatch();
        Batch* prepare(uint64_t size);
        void write(Batch& batch, const std::byte* source, uint64_t size);
        void waitForAll();

        Context& m_context;
        VkSemaphore m_timeline{VK_NULL_HANDLE};
        std::vector<Batch> m_batches;
        Batch* m_recording{nullptr};
        UploadTicket m_submitted{0};
        UploadTicket m_completed{0};
    };
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_UPLOADER_HPP
