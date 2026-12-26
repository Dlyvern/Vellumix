#include "vellumix/gpu/dlss.hpp"

#include "command_list_impl.hpp"
#include "device_impl.hpp"
#include "dlss.hpp"
#include "vk_format.hpp"

#include "vellumix/core/log.hpp"

#include <nvsdk_ngx_helpers_vk.h>
#include <nvsdk_ngx_vk.h>

#include <filesystem>
#include <string>

namespace vlx::gpu
{
    std::vector<const char*> vk::getDlssExtensions()
    {
        return {
            VK_NVX_BINARY_IMPORT_EXTENSION_NAME,
            VK_NVX_IMAGE_VIEW_HANDLE_EXTENSION_NAME,
            VK_KHR_BUFFER_DEVICE_ADDRESS_EXTENSION_NAME,
            VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME,
        };
    }

    struct Dlss::Impl
    {
        struct Session
        {
            explicit Session(VkDevice device) : device(device) {}
            ~Session() { NVSDK_NGX_VULKAN_Shutdown1(device); }
            Session(const Session&) = delete;
            Session& operator=(const Session&) = delete;

            VkDevice device{VK_NULL_HANDLE};
        };

        NVSDK_NGX_Result createFeature(VkCommandBuffer commandBuffer);
        static NVSDK_NGX_Resource_VK toResource(const vk::TextureSlot& slot, bool written);
        static void addBarrier(VkCommandBuffer commandBuffer, VkPipelineStageFlags2 from, VkPipelineStageFlags2 to);

        std::shared_ptr<Session> session;
        vk::DeletionQueue* deletions{nullptr};
        NVSDK_NGX_Handle* feature{nullptr};
        NVSDK_NGX_Parameter* parameters{nullptr};
        DlssDesc desc;
        bool prepared{false};
    };

    NVSDK_NGX_Result Dlss::Impl::createFeature(VkCommandBuffer commandBuffer)
    {
        const NVSDK_NGX_Result result = NVSDK_NGX_VULKAN_AllocateParameters(&parameters);

        if(NVSDK_NGX_FAILED(result))
            return result;

        parameters->Set(NVSDK_NGX_Parameter_FreeMemOnReleaseFeature, 1);

        NVSDK_NGX_DLSS_Create_Params params{};
        params.Feature.InWidth = desc.renderExtent.width;
        params.Feature.InHeight = desc.renderExtent.height;
        params.Feature.InTargetWidth = desc.outputExtent.width;
        params.Feature.InTargetHeight = desc.outputExtent.height;
        params.InFeatureCreateFlags = NVSDK_NGX_DLSS_Feature_Flags_IsHDR | NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;

        switch(desc.quality)
        {
            case DlssQuality::Quality: params.Feature.InPerfQualityValue = NVSDK_NGX_PerfQuality_Value_MaxQuality; break;
            case DlssQuality::Balanced: params.Feature.InPerfQualityValue = NVSDK_NGX_PerfQuality_Value_Balanced; break;
            case DlssQuality::Performance: params.Feature.InPerfQualityValue = NVSDK_NGX_PerfQuality_Value_MaxPerf; break;
        }

        return NGX_VULKAN_CREATE_DLSS_EXT1(session->device, commandBuffer, 1, 1, &feature, parameters, &params);
    }

    NVSDK_NGX_Resource_VK Dlss::Impl::toResource(const vk::TextureSlot& slot, bool written)
    {
        const VkImageAspectFlags aspect = vk::isDepthFormat(slot.format) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        return NVSDK_NGX_Create_ImageView_Resource_VK(slot.view, slot.image, {aspect, 0, 1, 0, 1}, slot.format, slot.extent.width, slot.extent.height, written);
    }

    void Dlss::Impl::addBarrier(VkCommandBuffer commandBuffer, VkPipelineStageFlags2 from, VkPipelineStageFlags2 to)
    {
        VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        barrier.srcStageMask = from;
        barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
        barrier.dstStageMask = to;
        barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;

        VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        dependency.memoryBarrierCount = 1;
        dependency.pMemoryBarriers = &barrier;

        vkCmdPipelineBarrier2(commandBuffer, &dependency);
    }

    Dlss::Dlss(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

    Dlss::~Dlss()
    {
        release();
    }

    std::unique_ptr<Dlss> Dlss::create(Device& device)
    {
        const vk::Context& context = *device.impl().context;

        if(!context.hasOptionalExtensions())
        {
            VLX_WARN("DLSS is not available, it needs an NVIDIA RTX card");
            return nullptr;
        }

        NVSDK_NGX_FeatureCommonInfo common{};
        common.LoggingInfo.MinimumLoggingLevel = NVSDK_NGX_LOGGING_LEVEL_OFF;
        common.LoggingInfo.DisableOtherLoggingSinks = true;
        common.LoggingInfo.LoggingCallback = [](const char* message, NVSDK_NGX_Logging_Level, NVSDK_NGX_Feature)
        {
            VLX_INFO("[dlss] {}", message);
        };

        const std::wstring dataPath = std::filesystem::temp_directory_path().wstring();

        NVSDK_NGX_Result result = NVSDK_NGX_VULKAN_Init_with_ProjectID("12345678-1234-1234-1234-123456789012",
            NVSDK_NGX_ENGINE_TYPE_CUSTOM, "0.0.1", dataPath.c_str(), context.getInstance(), context.getPhysicalDevice(),
            context.getDevice(), vkGetInstanceProcAddr, vkGetDeviceProcAddr, &common);

        if(NVSDK_NGX_FAILED(result))
        {
            VLX_WARN("Failed to start DLSS ({:#x})", static_cast<uint32_t>(result));
            return nullptr;
        }

        auto impl = std::make_unique<Impl>();
        impl->session = std::make_shared<Impl::Session>(context.getDevice());
        impl->deletions = device.impl().deletions.get();

        NVSDK_NGX_Parameter* capabilities{nullptr};
        result = NVSDK_NGX_VULKAN_GetCapabilityParameters(&capabilities);

        if(NVSDK_NGX_FAILED(result))
        {
            VLX_WARN("Failed to ask DLSS what it supports ({:#x})", static_cast<uint32_t>(result));
            return nullptr;
        }

        int available{0};
        int needsNewerDriver{0};
        int initResult{0};

        capabilities->Get(NVSDK_NGX_Parameter_SuperSampling_Available, &available);
        capabilities->Get(NVSDK_NGX_Parameter_SuperSampling_NeedsUpdatedDriver, &needsNewerDriver);
        capabilities->Get(NVSDK_NGX_Parameter_SuperSampling_FeatureInitResult, &initResult);

        NVSDK_NGX_VULKAN_DestroyParameters(capabilities);

        if(!available)
        {
            const char* reason = "";

            if(needsNewerDriver)
                reason = ", it needs a newer NVIDIA driver";
            else if(initResult == static_cast<int>(NVSDK_NGX_Result_FAIL_FeatureNotFound))
                reason = ", NVIDIA's DLSS file is not beside the program";

            VLX_WARN("DLSS is not available{} ({:#x})", reason, static_cast<uint32_t>(initResult));
            return nullptr;
        }

        return std::unique_ptr<Dlss>(new Dlss(std::move(impl)));
    }

    bool Dlss::prepare(CommandList& commands, const DlssDesc& desc)
    {
        const DlssDesc& old = m_impl->desc;

        const bool same = old.quality == desc.quality
            && old.renderExtent.width == desc.renderExtent.width && old.renderExtent.height == desc.renderExtent.height
            && old.outputExtent.width == desc.outputExtent.width && old.outputExtent.height == desc.outputExtent.height;

        if(m_impl->prepared && same)
            return m_impl->feature != nullptr;

        release();
        m_impl->desc = desc;
        m_impl->prepared = true;

        const NVSDK_NGX_Result result = m_impl->createFeature(commands.impl().commandBuffer);
        commands.impl().boundPipeline = CommandList::Impl::BoundPipeline::None;

        if(NVSDK_NGX_FAILED(result))
        {
            VLX_ERROR("Failed to prepare DLSS for {}x{} to {}x{} ({:#x})", desc.renderExtent.width, desc.renderExtent.height,
                desc.outputExtent.width, desc.outputExtent.height, static_cast<uint32_t>(result));
            m_impl->feature = nullptr;
            return false;
        }

        return true;
    }

    bool Dlss::render(CommandList& commands, const DlssFrame& frame)
    {
        if(!m_impl->feature)
        {
            VLX_ERROR("DLSS must be prepared before it renders");
            return false;
        }

        CommandList::Impl& list = commands.impl();

        if(list.rendering)
        {
            VLX_ERROR("DLSS is not allowed between beginRendering and endRendering");
            return false;
        }

        const vk::TextureSlot* color = list.texturePool->get(frame.color);
        const vk::TextureSlot* depth = list.texturePool->get(frame.depth);
        const vk::TextureSlot* motion = list.texturePool->get(frame.motion);
        const vk::TextureSlot* output = list.texturePool->get(frame.output);

        if(!color || !depth || !motion || !output)
        {
            VLX_ERROR("DLSS needs a color, a depth, a motion and an output texture");
            return false;
        }

        for(const TextureHandle texture : {frame.color, frame.depth, frame.motion})
            commands.transition(texture, TextureState::Sampled);

        commands.transition(frame.output, TextureState::ComputeWrite);

        NVSDK_NGX_Resource_VK colorResource = Impl::toResource(*color, false);
        NVSDK_NGX_Resource_VK depthResource = Impl::toResource(*depth, false);
        NVSDK_NGX_Resource_VK motionResource = Impl::toResource(*motion, false);
        NVSDK_NGX_Resource_VK outputResource = Impl::toResource(*output, true);

        NVSDK_NGX_VK_DLSS_Eval_Params params{};
        params.Feature.pInColor = &colorResource;
        params.Feature.pInOutput = &outputResource;
        params.pInDepth = &depthResource;
        params.pInMotionVectors = &motionResource;
        params.InJitterOffsetX = frame.jitterX;
        params.InJitterOffsetY = frame.jitterY;
        params.InMVScaleX = frame.motionScaleX;
        params.InMVScaleY = frame.motionScaleY;
        params.InPreExposure = frame.preExposure;
        params.InExposureScale = frame.preExposure;
        params.InReset = frame.reset ? 1 : 0;
        params.InRenderSubrectDimensions.Width = m_impl->desc.renderExtent.width;
        params.InRenderSubrectDimensions.Height = m_impl->desc.renderExtent.height;

        Impl::addBarrier(list.commandBuffer, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_2_CLEAR_BIT);

        const NVSDK_NGX_Result result = NGX_VULKAN_EVALUATE_DLSS_EXT(list.commandBuffer, m_impl->feature, m_impl->parameters, &params);
        list.boundPipeline = CommandList::Impl::BoundPipeline::None;

        Impl::addBarrier(list.commandBuffer, VK_PIPELINE_STAGE_2_CLEAR_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
        commands.transition(frame.output, TextureState::Sampled);

        if(NVSDK_NGX_FAILED(result))
        {
            VLX_ERROR("DLSS failed to draw the picture ({:#x})", static_cast<uint32_t>(result));
            release();
            m_impl->prepared = true;
            return false;
        }

        return true;
    }

    void Dlss::release()
    {
        m_impl->prepared = false;

        if(!m_impl->parameters)
            return;

        m_impl->deletions->add([session = m_impl->session, feature = m_impl->feature, parameters = m_impl->parameters]
        {
            if(feature)
                NVSDK_NGX_VULKAN_ReleaseFeature(feature);

            NVSDK_NGX_VULKAN_DestroyParameters(parameters);
        });

        m_impl->feature = nullptr;
        m_impl->parameters = nullptr;
    }
} //namespace vlx::gpu
