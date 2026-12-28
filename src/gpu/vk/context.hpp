#ifndef VLX_GPU_VK_CONTEXT_HPP
#define VLX_GPU_VK_CONTEXT_HPP

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <vulkan/vulkan_core.h>

#include "volk.h"
#include "vk_mem_alloc.h"

namespace vlx::gpu::vk
{
    struct ContextDesc
    {
        bool useValidation{false};
        std::string gpuName;
        std::vector<const char*> optionalDeviceExtensions;
        std::string applicationName;
    };

    class Context
    {
    public:
        static std::unique_ptr<Context> create(const ContextDesc& desc);
        ~Context();
        Context(const Context&) = delete;
        Context& operator=(const Context&) = delete;
        Context(const ContextDesc& desc);

        VkDevice getDevice() const;
        VkPhysicalDevice getPhysicalDevice() const;
        VkInstance getInstance() const;
        VmaAllocator getAllocator() const;
        bool hasMemoryBudget() const;
        bool hasOptionalExtensions() const;

        bool supportsTimestamps() const;
        float getTimestampPeriod() const;
        uint64_t getTimestampMask() const;

        uint32_t getMaxTextureSize() const;

        const std::string& getGpuName() const;
        const std::vector<std::string>& getGpuNames() const;

        uint32_t getQueueFamily() const;
        VkQueue getQueue() const;

    private:
        void createInstance();
        void createDebugMessenger();
        void pickPhysicalDevice();
        void createDevice();
        void createAllocator();
        void cleanup();
        bool checkValidationLayers(const std::vector<const char*>& requiredLayers);
        bool checkInstanceExtensions(const std::vector<const char*>& extensions, const std::vector<const char*>& layers);
        bool hasInstanceExtension(const char* extensionName) const;

        ContextDesc m_contextDesc;

        VkInstance m_instance{VK_NULL_HANDLE};
        VkDebugUtilsMessengerEXT m_debugMessenger{VK_NULL_HANDLE};

        VkPhysicalDevice m_physicalDevice{VK_NULL_HANDLE};
        uint32_t m_queueFamily{0};
        std::string m_gpuName;
        std::vector<std::string> m_gpuNames;

        VkDevice m_device{VK_NULL_HANDLE};
        VkQueue m_queue{VK_NULL_HANDLE};
        VmaAllocator m_allocator{VK_NULL_HANDLE};
        bool m_hasMemoryBudget{false};
        bool m_hasOptionalExtensions{false};

        bool m_supportsTimestamps{false};
        float m_timestampPeriod{0.0f};
        uint64_t m_timestampMask{0};
        uint32_t m_maxTextureSize{0};
    };
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_CONTEXT_HPP
