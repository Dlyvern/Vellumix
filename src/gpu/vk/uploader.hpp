#ifndef VLX_GPU_VK_UPLOADER_HPP
#define VLX_GPU_VK_UPLOADER_HPP

#include "context.hpp"

#include "volk.h"
#include "vk_mem_alloc.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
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
        uint64_t firstByte{0};
        uint64_t byteCount{UINT64_MAX};
    };

    class Uploader
    {
    public:
        static std::unique_ptr<Uploader> create(Context& context);
        ~Uploader();
        Uploader(const Uploader&) = delete;
        Uploader& operator=(const Uploader&) = delete;

        std::optional<uint64_t> uploadTexture(const TextureUpload& upload);
        bool uploadBuffer(VkBuffer buffer, uint64_t offset, const void* data, uint64_t size);

        void reserveRoom();
        uint64_t getRoom();
        bool flush();
        void waitForAll();

    private:
        static constexpr uint64_t k_batchSize = 8 * 1024 * 1024;
        static constexpr uint64_t k_copyAlignment = 16;
        static constexpr size_t k_maxBatches = 4;
        static constexpr uint64_t k_largestRow = 256 * 1024;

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

        bool readProgress();
        Batch* findFreeBatch();
        Batch* beginBatch();
        Batch* prepare(uint64_t size);
        void write(Batch& batch, const std::byte* source, uint64_t size);
        void wait(UploadTicket ticket);

        Context& m_context;
        VkSemaphore m_timeline{VK_NULL_HANDLE};
        std::vector<Batch> m_batches;
        Batch* m_recording{nullptr};
        UploadTicket m_submitted{0};
        UploadTicket m_completed{0};
    };
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_UPLOADER_HPP
