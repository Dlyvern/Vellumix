#include "context.hpp"

#include "surface.hpp"
#include "vk_errors.hpp"

#include "vellumix/core/log.hpp"
#include "vellumix/platform/diagnostics.hpp"

#include <algorithm>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <vector>

namespace vlx::gpu::vk
{
    namespace
    {
        struct BaselineFeatures
        {
            VkPhysicalDeviceFeatures2 core{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
            VkPhysicalDeviceVulkan12Features v12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
            VkPhysicalDeviceVulkan13Features v13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};

            BaselineFeatures()
            {
                core.pNext = &v12;
                v12.pNext = &v13;
            }

            BaselineFeatures(const BaselineFeatures&) = delete;
            BaselineFeatures& operator=(const BaselineFeatures&) = delete;
        };

        void enableBaselineFeatures(BaselineFeatures& features)
        {
            features.core.features.samplerAnisotropy = VK_TRUE;
            features.core.features.textureCompressionBC = VK_TRUE;
            features.core.features.depthClamp = VK_TRUE;
            features.core.features.dualSrcBlend = VK_TRUE;
            features.core.features.multiDrawIndirect = VK_TRUE;
            features.core.features.drawIndirectFirstInstance = VK_TRUE;
            features.core.features.shaderStorageImageExtendedFormats = VK_TRUE;
            features.core.features.shaderStorageImageArrayDynamicIndexing = VK_TRUE;

            features.v12.drawIndirectCount = VK_TRUE;
            features.v12.bufferDeviceAddress = VK_TRUE;
            features.v12.runtimeDescriptorArray = VK_TRUE;
            features.v12.descriptorBindingPartiallyBound = VK_TRUE;
            features.v12.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
            features.v12.descriptorBindingStorageImageUpdateAfterBind = VK_TRUE;
            features.v12.descriptorBindingUpdateUnusedWhilePending = VK_TRUE;
            features.v12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
            features.v12.hostQueryReset = VK_TRUE;
            features.v12.timelineSemaphore = VK_TRUE;

            features.v13.dynamicRendering = VK_TRUE;
            features.v13.synchronization2 = VK_TRUE;
            features.v13.shaderDemoteToHelperInvocation = VK_TRUE;
        }

        const char* missingBaselineFeature(VkPhysicalDevice physicalDevice)
        {
            BaselineFeatures supported;
            vkGetPhysicalDeviceFeatures2(physicalDevice, &supported.core);

            if (!supported.core.features.samplerAnisotropy) return "samplerAnisotropy";
            if (!supported.core.features.textureCompressionBC) return "textureCompressionBC";
            if (!supported.core.features.depthClamp) return "depthClamp";
            if (!supported.core.features.dualSrcBlend) return "dualSrcBlend";
            if (!supported.core.features.multiDrawIndirect) return "multiDrawIndirect";
            if (!supported.core.features.drawIndirectFirstInstance) return "drawIndirectFirstInstance";
            if (!supported.core.features.shaderStorageImageExtendedFormats) return "shaderStorageImageExtendedFormats";
            if (!supported.core.features.shaderStorageImageArrayDynamicIndexing) return "shaderStorageImageArrayDynamicIndexing";

            if (!supported.v12.drawIndirectCount) return "drawIndirectCount";
            if (!supported.v12.bufferDeviceAddress) return "bufferDeviceAddress";
            if (!supported.v12.runtimeDescriptorArray) return "runtimeDescriptorArray";
            if (!supported.v12.descriptorBindingPartiallyBound) return "descriptorBindingPartiallyBound";
            if (!supported.v12.descriptorBindingSampledImageUpdateAfterBind) return "descriptorBindingSampledImageUpdateAfterBind";
            if (!supported.v12.descriptorBindingStorageImageUpdateAfterBind) return "descriptorBindingStorageImageUpdateAfterBind";
            if (!supported.v12.descriptorBindingUpdateUnusedWhilePending) return "descriptorBindingUpdateUnusedWhilePending";
            if (!supported.v12.shaderSampledImageArrayNonUniformIndexing) return "shaderSampledImageArrayNonUniformIndexing";
            if (!supported.v12.hostQueryReset) return "hostQueryReset";
            if (!supported.v12.timelineSemaphore) return "timelineSemaphore";

            if (!supported.v13.dynamicRendering) return "dynamicRendering";
            if (!supported.v13.synchronization2) return "synchronization2";
            if (!supported.v13.shaderDemoteToHelperInvocation) return "shaderDemoteToHelperInvocation";

            return nullptr;
        }

        bool hasDeviceExtension(VkPhysicalDevice physicalDevice, const char* extensionName)
        {
            uint32_t extensionCount{0};
            vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr);

            std::vector<VkExtensionProperties> extensions(extensionCount);
            vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, extensions.data());

            for (const VkExtensionProperties& extension : extensions)
                if (std::strcmp(extension.extensionName, extensionName) == 0)
                    return true;

            return false;
        }

        std::optional<uint32_t> findQueueFamily(VkPhysicalDevice physicalDevice)
        {
            uint32_t familyCount{0};
            vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &familyCount, nullptr);

            std::vector<VkQueueFamilyProperties> families(familyCount);
            vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &familyCount, families.data());

            for (uint32_t index = 0; index < familyCount; ++index)
            {
                const bool graphics = (families[index].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0;
                const bool compute = (families[index].queueFlags & VK_QUEUE_COMPUTE_BIT) != 0;

                const bool present = canPresent(physicalDevice, index);

                if (graphics && compute && present)
                    return index;
            }

            return std::nullopt;
        }
    }

    std::unique_ptr<Context> Context::create(const ContextDesc& desc)
    {
        try
        {
            return std::make_unique<Context>(desc);
        }
        catch (const std::exception& ex)
        {
            VLX_ERROR("Got exception while creating vk context: {}", ex.what());
            return nullptr;
        }
    }

    Context::Context(const ContextDesc& desc) : m_contextDesc(desc)
    {
        try
        {
            if(VkResult result = volkInitialize(); result != VK_SUCCESS)
                throw std::runtime_error("Failed to init volk " + vkResultToString(result));

            createInstance();
            volkLoadInstance(m_instance);
            createDebugMessenger();
            pickPhysicalDevice();
            createDevice();
            createAllocator();
        }
        catch (...)
        {
            cleanup();
            throw;
        }
    }

    void Context::createInstance()
    {
        VkApplicationInfo appInfo{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        appInfo.pApplicationName = "test";
        appInfo.applicationVersion = VK_MAKE_API_VERSION(0, 0, 0, 0);

        appInfo.pEngineName = "test";
        appInfo.engineVersion = VK_MAKE_API_VERSION(0, 0, 0, 0);

        appInfo.apiVersion = VK_API_VERSION_1_3;

        std::vector<const char*> extensions = {
            VK_KHR_SURFACE_EXTENSION_NAME,
            platformSurfaceExtension(),
        };

        std::vector<const char*> layers;

        if(m_contextDesc.useValidation || hasInstanceExtension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME))
            extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);

        if(m_contextDesc.useValidation)
        {
            layers.push_back("VK_LAYER_KHRONOS_validation");
            extensions.push_back(VK_EXT_LAYER_SETTINGS_EXTENSION_NAME);
        }

        if(!checkValidationLayers(layers))
            throw std::runtime_error("Required Vulkan layers are unavailable");

        if(!checkInstanceExtensions(extensions, layers))
            throw std::runtime_error("Required Vulkan instance extensions are unavailable");

        VkInstanceCreateInfo createInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};

        const VkBool32 enableSyncValidation = VK_TRUE;

        const VkLayerSettingEXT layerSettings[]
        {
            {"VK_LAYER_KHRONOS_validation", "validate_sync", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1, &enableSyncValidation},
            {"VK_LAYER_KHRONOS_validation", "syncval_shader_accesses_heuristic", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1, &enableSyncValidation},
            {"VK_LAYER_KHRONOS_validation", "syncval_submit_time_validation", VK_LAYER_SETTING_TYPE_BOOL32_EXT, 1, &enableSyncValidation}
        };

        VkLayerSettingsCreateInfoEXT layerSettingsCI{VK_STRUCTURE_TYPE_LAYER_SETTINGS_CREATE_INFO_EXT};
        layerSettingsCI.settingCount = std::size(layerSettings);
        layerSettingsCI.pSettings = layerSettings;

        if(m_contextDesc.useValidation)
        {
            createInfo.pNext = &layerSettingsCI;
        }

        createInfo.pApplicationInfo = &appInfo;
        createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        createInfo.ppEnabledExtensionNames = extensions.data();
        createInfo.enabledLayerCount = static_cast<uint32_t>(layers.size());
        createInfo.ppEnabledLayerNames = layers.data();

        if(VkResult result = vkCreateInstance(&createInfo, nullptr, &m_instance); result != VK_SUCCESS)
            throw std::runtime_error("Failed to create Vulkan instance: " + vkResultToString(result));
    }

    void Context::pickPhysicalDevice()
    {
        uint32_t physicalDeviceCount{0};
        vkEnumeratePhysicalDevices(m_instance, &physicalDeviceCount, nullptr);

        std::vector<VkPhysicalDevice> physicalDevices(physicalDeviceCount);
        vkEnumeratePhysicalDevices(m_instance, &physicalDeviceCount, physicalDevices.data());

        struct Candidate
        {
            VkPhysicalDevice device{VK_NULL_HANDLE};
            uint32_t queueFamily{0};
            bool discrete{false};
            std::string name;
        };

        std::vector<Candidate> candidates;

        for (VkPhysicalDevice physicalDevice : physicalDevices)
        {
            VkPhysicalDeviceProperties properties{};
            vkGetPhysicalDeviceProperties(physicalDevice, &properties);

            std::optional<uint32_t> queueFamily;
            std::string skipReason;

            if (properties.apiVersion < VK_API_VERSION_1_3)
                skipReason = "needs Vulkan 1.3";
            else if (!hasDeviceExtension(physicalDevice, VK_KHR_SWAPCHAIN_EXTENSION_NAME))
                skipReason = "no swapchain support";
            else if (!(queueFamily = findQueueFamily(physicalDevice)))
                skipReason = "no graphics and compute queue that can present";
            else if (const char* feature = missingBaselineFeature(physicalDevice))
                skipReason = std::string("missing feature ") + feature;

            if (!skipReason.empty())
            {
                VLX_WARN("Skipping GPU \"{}\": {}", properties.deviceName, skipReason);
                continue;
            }

            candidates.push_back({physicalDevice, *queueFamily, properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU, properties.deviceName});
        }

        if (candidates.empty())
            throw std::runtime_error("No suitable GPU found");

        std::stable_partition(candidates.begin(), candidates.end(), [](const Candidate& candidate) { return candidate.discrete; });

        for (const Candidate& candidate : candidates)
            m_gpuNames.push_back(candidate.name);

        auto picked = std::find_if(candidates.begin(), candidates.end(), [this](const Candidate& candidate) { return candidate.name == m_contextDesc.gpuName; });

        if (picked == candidates.end())
        {
            picked = candidates.begin();

            if (!m_contextDesc.gpuName.empty())
                VLX_WARN("GPU \"{}\" is not available", m_contextDesc.gpuName);
        }

        m_physicalDevice = picked->device;
        m_queueFamily = picked->queueFamily;
        m_gpuName = picked->name;

        VLX_INFO("Using GPU \"{}\"", m_gpuName);

        VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
        VkPhysicalDeviceProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &driver};
        vkGetPhysicalDeviceProperties2(m_physicalDevice, &properties);

        platform::Diagnostics::setGraphicsCard(m_gpuName, std::string(driver.driverName) + " " + driver.driverInfo);
    }

    void Context::createDevice()
    {
        const float queuePriority{1.0f};

        VkDeviceQueueCreateInfo queueCI{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queueCI.queueFamilyIndex = m_queueFamily;
        queueCI.queueCount = 1;
        queueCI.pQueuePriorities = &queuePriority;

        std::vector<const char*> extensions = {
            VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        };

        m_hasMemoryBudget = hasDeviceExtension(m_physicalDevice, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);

        if(m_hasMemoryBudget)
            extensions.push_back(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);

        const std::vector<const char*>& optional = m_contextDesc.optionalDeviceExtensions;

        m_hasOptionalExtensions = !optional.empty() && std::all_of(optional.begin(), optional.end(),
            [this](const char* extension) { return hasDeviceExtension(m_physicalDevice, extension); });

        if(m_hasOptionalExtensions)
            extensions.insert(extensions.end(), optional.begin(), optional.end());

        BaselineFeatures features;
        enableBaselineFeatures(features);

        VkDeviceCreateInfo deviceCI{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        deviceCI.pNext = &features.core;
        deviceCI.queueCreateInfoCount = 1;
        deviceCI.pQueueCreateInfos = &queueCI;
        deviceCI.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        deviceCI.ppEnabledExtensionNames = extensions.data();

        if (VkResult result = vkCreateDevice(m_physicalDevice, &deviceCI, nullptr, &m_device); result != VK_SUCCESS)
            throw std::runtime_error("Failed to create Vulkan device: " + vkResultToString(result));

        volkLoadDevice(m_device);

        vkGetDeviceQueue(m_device, m_queueFamily, 0, &m_queue);

        uint32_t familyCount{0};
        vkGetPhysicalDeviceQueueFamilyProperties(m_physicalDevice, &familyCount, nullptr);

        std::vector<VkQueueFamilyProperties> families(familyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(m_physicalDevice, &familyCount, families.data());

        VkPhysicalDeviceProperties properties{};
        vkGetPhysicalDeviceProperties(m_physicalDevice, &properties);

        m_maxTextureSize = properties.limits.maxImageDimension2D;

        const uint32_t validBits = families[m_queueFamily].timestampValidBits;

        m_timestampPeriod = properties.limits.timestampPeriod;
        m_timestampMask = validBits >= 64 ? ~0ull : (1ull << validBits) - 1;
        m_supportsTimestamps = validBits > 0 && m_timestampPeriod > 0.0f;

        if(!m_supportsTimestamps)
            VLX_WARN("GPU timestamps are not supported on this queue, GPU timings are disabled");
    }

    void Context::createAllocator()
    {
        VmaAllocatorCreateInfo allocatorCI{};
        allocatorCI.flags = VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;

        if(m_hasMemoryBudget)
            allocatorCI.flags |= VMA_ALLOCATOR_CREATE_EXT_MEMORY_BUDGET_BIT;
        allocatorCI.instance = m_instance;
        allocatorCI.physicalDevice = m_physicalDevice;
        allocatorCI.device = m_device;
        allocatorCI.vulkanApiVersion = VK_API_VERSION_1_3;

        VmaVulkanFunctions vulkanFunctions{};

        if (VkResult result = vmaImportVulkanFunctionsFromVolk(&allocatorCI, &vulkanFunctions); result != VK_SUCCESS)
            throw std::runtime_error("Failed to import Vulkan functions into VMA: " + vkResultToString(result));

        allocatorCI.pVulkanFunctions = &vulkanFunctions;

        if (VkResult result = vmaCreateAllocator(&allocatorCI, &m_allocator); result != VK_SUCCESS)
            throw std::runtime_error("Failed to create VMA allocator: " + vkResultToString(result));
    }

    void Context::createDebugMessenger()
    {
        if(!m_contextDesc.useValidation)
            return;

        if (!vkCreateDebugUtilsMessengerEXT)
            return;

        VkDebugUtilsMessengerCreateInfoEXT messengerCI{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};

        messengerCI.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT
                                    | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;

        messengerCI.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT
                                | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT
                                | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;

        messengerCI.pfnUserCallback = [](VkDebugUtilsMessageSeverityFlagBitsEXT severity,
            VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT* callbackData, void*) -> VkBool32
        {
            const bool isError = (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0;

            if (isError)
                VLX_ERROR("[vulkan] {}", callbackData->pMessage);
            else
                VLX_WARN("[vulkan] {}", callbackData->pMessage);

            return VK_FALSE;
        };

        if (vkCreateDebugUtilsMessengerEXT(m_instance, &messengerCI, nullptr, &m_debugMessenger) != VK_SUCCESS)
            VLX_WARN("Failed to create debug messenger");
    }

    bool Context::checkInstanceExtensions(const std::vector<const char*>& extensions, const std::vector<const char*>& layers)
    {
        std::vector<VkExtensionProperties> availableExtensions;

        auto collect = [&availableExtensions](const char* layerName)
        {
            uint32_t extensionCount = 0;

            if (vkEnumerateInstanceExtensionProperties(layerName, &extensionCount, nullptr) != VK_SUCCESS)
                return;

            const size_t offset = availableExtensions.size();
            availableExtensions.resize(offset + extensionCount);

            if (vkEnumerateInstanceExtensionProperties(layerName, &extensionCount,
                    availableExtensions.data() + offset) != VK_SUCCESS)
                availableExtensions.resize(offset);
        };

        collect(nullptr);

        for (const char* layer : layers)
            collect(layer);

        for (const char* required : extensions)
        {
            bool found = false;

            for (const auto& available : availableExtensions)
            {
                if (std::strcmp(required, available.extensionName) == 0)
                {
                    found = true;
                    break;
                }
            }

            if (!found)
            {
                VLX_ERROR("Missing Vulkan instance extension: {}", required);
                return false;
            }
        }

        return true;
    }

    bool Context::hasInstanceExtension(const char* extensionName) const
    {
        uint32_t extensionCount{0};

        if(vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr) != VK_SUCCESS)
            return false;

        std::vector<VkExtensionProperties> extensions(extensionCount);

        if(vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, extensions.data()) != VK_SUCCESS)
            return false;

        return std::any_of(extensions.begin(), extensions.end(), [extensionName](const VkExtensionProperties& extension)
        {
            return std::strcmp(extension.extensionName, extensionName) == 0;
        });
    }

    bool Context::checkValidationLayers(const std::vector<const char*>& requiredLayers)
    {
        uint32_t layerCount = 0;

        if(vkEnumerateInstanceLayerProperties(&layerCount, nullptr) != VK_SUCCESS)
            return false;

        std::vector<VkLayerProperties> availableLayers(layerCount);

        if(vkEnumerateInstanceLayerProperties(&layerCount, availableLayers.data()) != VK_SUCCESS)
            return false;

        for (const char* required : requiredLayers)
        {
            auto found = std::find_if(availableLayers.begin(), availableLayers.end(),
            [&required](const VkLayerProperties& available)
            {
                return std::strcmp(required, available.layerName) == 0;
            });

            if (found == availableLayers.end())
            {
                VLX_ERROR("Missing Vulkan layer: {}", required);
                return false;
            }
        }

        return true;
    }

    VkDevice Context::getDevice() const
    {
        return m_device;
    }

    VkPhysicalDevice Context::getPhysicalDevice() const
    {
        return m_physicalDevice;
    }

    VkInstance Context::getInstance() const
    {
        return m_instance;
    }

    VmaAllocator Context::getAllocator() const
    {
        return m_allocator;
    }

    bool Context::hasMemoryBudget() const
    {
        return m_hasMemoryBudget;
    }

    bool Context::hasOptionalExtensions() const
    {
        return m_hasOptionalExtensions;
    }

    bool Context::supportsTimestamps() const
    {
        return m_supportsTimestamps;
    }

    uint32_t Context::getMaxTextureSize() const
    {
        return m_maxTextureSize;
    }

    const std::string& Context::getGpuName() const
    {
        return m_gpuName;
    }

    const std::vector<std::string>& Context::getGpuNames() const
    {
        return m_gpuNames;
    }

    float Context::getTimestampPeriod() const
    {
        return m_timestampPeriod;
    }

    uint64_t Context::getTimestampMask() const
    {
        return m_timestampMask;
    }

    uint32_t Context::getQueueFamily() const
    {
        return m_queueFamily;
    }

    VkQueue Context::getQueue() const
    {
        return m_queue;
    }

    void Context::cleanup()
    {
        if (m_device)
        {
            vkDeviceWaitIdle(m_device);

            if (m_allocator)
                vmaDestroyAllocator(m_allocator);

            vkDestroyDevice(m_device, nullptr);
        }

        if (m_debugMessenger)
            vkDestroyDebugUtilsMessengerEXT(m_instance, m_debugMessenger, nullptr);

        if (m_instance)
            vkDestroyInstance(m_instance, nullptr);
    }

    Context::~Context()
    {
        cleanup();
    }
} //namespace vlx::gpu::vk
