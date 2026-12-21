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

        ContextDesc m_contextDesc;

        VkInstance m_instance{VK_NULL_HANDLE};
        VkDebugUtilsMessengerEXT m_debugMessenger{VK_NULL_HANDLE};

        VkPhysicalDevice m_physicalDevice{VK_NULL_HANDLE};
        uint32_t m_queueFamily{0};

        VkDevice m_device{VK_NULL_HANDLE};
        VkQueue m_queue{VK_NULL_HANDLE};
        VmaAllocator m_allocator{VK_NULL_HANDLE};
    };
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_CONTEXT_HPP
