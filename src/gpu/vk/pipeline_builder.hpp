#ifndef VLX_GPU_VK_PIPELINE_BUILDER_HPP
#define VLX_GPU_VK_PIPELINE_BUILDER_HPP

#include "bindless_set.hpp"
#include "context.hpp"
#include "pipeline_cache.hpp"

#include "vellumix/gpu/pipeline.hpp"

#include "volk.h"

#include <cstdint>
#include <vector>

namespace vlx::gpu::vk
{
    class PipelineBuilder
    {
    public:
        static constexpr uint32_t k_pushConstantSize = 128;

        PipelineBuilder(const Context& context, const BindlessSet& bindless, const PipelineCache& cache);
        ~PipelineBuilder();
        PipelineBuilder(const PipelineBuilder&) = delete;
        PipelineBuilder& operator=(const PipelineBuilder&) = delete;

        VkPipeline create(const GraphicsPipelineDesc& desc) const;
        VkPipeline create(const ComputePipelineDesc& desc) const;

        VkPipelineLayout getLayout(const GraphicsPipelineDesc& desc) const;
        VkPipelineLayout getLayout(const ComputePipelineDesc& desc) const;

    private:
        class ShaderModule
        {
        public:
            ShaderModule(VkDevice device, const Shader& shader);
            ~ShaderModule();
            ShaderModule(const ShaderModule&) = delete;
            ShaderModule& operator=(const ShaderModule&) = delete;

            VkShaderModule get() const;

        private:
            VkDevice m_device{VK_NULL_HANDLE};
            VkShaderModule m_module{VK_NULL_HANDLE};
        };

        class Specialization
        {
        public:
            explicit Specialization(const std::vector<SpecializationConstant>& constants);
            Specialization(const Specialization&) = delete;
            Specialization& operator=(const Specialization&) = delete;

            const VkSpecializationInfo* get() const;

        private:
            std::vector<VkSpecializationMapEntry> m_entries;
            VkSpecializationInfo m_info{};
        };

        static VkPipelineShaderStageCreateInfo makeStage(VkShaderStageFlagBits stage, const ShaderModule& module, const Specialization& specialization);

        VkPipelineLayout createLayout(const BindlessSet& bindless, VkShaderStageFlags stages) const;

        const Context& m_context;
        const PipelineCache& m_cache;
        VkPipelineLayout m_graphicsLayout{VK_NULL_HANDLE};
        VkPipelineLayout m_computeLayout{VK_NULL_HANDLE};
    };
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_PIPELINE_BUILDER_HPP
