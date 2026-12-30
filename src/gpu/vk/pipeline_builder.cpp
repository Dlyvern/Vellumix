#include "pipeline_builder.hpp"

#include "vk_errors.hpp"
#include "vk_format.hpp"

#include "vellumix/core/log.hpp"

#include <cstddef>
#include <iterator>
#include <span>

namespace vlx::gpu::vk
{
    PipelineBuilder::ShaderModule::ShaderModule(VkDevice device, const Shader& shader) : m_device(device)
    {
        if(shader.empty())
            return;

        const std::span<const uint32_t> code = shader.getCode();

        VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        info.codeSize = code.size_bytes();
        info.pCode = code.data();

        if(VkResult result = vkCreateShaderModule(m_device, &info, nullptr, &m_module); result != VK_SUCCESS)
            VLX_ERROR("Failed to create a shader: {}", vkResultToString(result));
    }

    PipelineBuilder::ShaderModule::~ShaderModule()
    {
        vkDestroyShaderModule(m_device, m_module, nullptr);
    }

    VkShaderModule PipelineBuilder::ShaderModule::get() const
    {
        return m_module;
    }

    PipelineBuilder::Specialization::Specialization(const std::vector<SpecializationConstant>& constants)
    {
        for(size_t i = 0; i < constants.size(); ++i)
            m_entries.push_back({constants[i].id, static_cast<uint32_t>(i * sizeof(SpecializationConstant) + offsetof(SpecializationConstant, value)), sizeof(uint32_t)});

        m_info.mapEntryCount = static_cast<uint32_t>(m_entries.size());
        m_info.pMapEntries = m_entries.data();
        m_info.dataSize = constants.size() * sizeof(SpecializationConstant);
        m_info.pData = constants.data();
    }

    const VkSpecializationInfo* PipelineBuilder::Specialization::get() const
    {
        return m_entries.empty() ? nullptr : &m_info;
    }

    PipelineBuilder::PipelineBuilder(const Context& context, const BindlessSet& bindless, const PipelineCache& cache) : m_context(context), m_cache(cache)
    {
        m_graphicsLayout = createLayout(bindless, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT);
        m_computeLayout = createLayout(bindless, VK_SHADER_STAGE_COMPUTE_BIT);
    }

    PipelineBuilder::~PipelineBuilder()
    {
        vkDestroyPipelineLayout(m_context.getDevice(), m_graphicsLayout, nullptr);
        vkDestroyPipelineLayout(m_context.getDevice(), m_computeLayout, nullptr);
    }

    VkPipelineLayout PipelineBuilder::getLayout(const GraphicsPipelineDesc&) const
    {
        return m_graphicsLayout;
    }

    VkPipelineLayout PipelineBuilder::getLayout(const ComputePipelineDesc&) const
    {
        return m_computeLayout;
    }

    VkPipelineLayout PipelineBuilder::createLayout(const BindlessSet& bindless, VkShaderStageFlags stages) const
    {
        const VkDescriptorSetLayout setLayout = bindless.getLayout();

        VkPushConstantRange pushRange{};
        pushRange.stageFlags = stages;
        pushRange.size = k_pushConstantSize;

        VkPipelineLayoutCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        info.setLayoutCount = 1;
        info.pSetLayouts = &setLayout;
        info.pushConstantRangeCount = 1;
        info.pPushConstantRanges = &pushRange;

        VkPipelineLayout layout{VK_NULL_HANDLE};

        if(VkResult result = vkCreatePipelineLayout(m_context.getDevice(), &info, nullptr, &layout); result != VK_SUCCESS)
            VLX_ERROR("Failed to create a pipeline layout: {}", vkResultToString(result));

        return layout;
    }

    VkPipelineShaderStageCreateInfo PipelineBuilder::makeStage(VkShaderStageFlagBits stage, const ShaderModule& module, const Specialization& specialization)
    {
        VkPipelineShaderStageCreateInfo info{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        info.stage = stage;
        info.module = module.get();
        info.pName = "main";
        info.pSpecializationInfo = specialization.get();
        return info;
    }

    VkPipeline PipelineBuilder::create(const GraphicsPipelineDesc& desc) const
    {
        if(desc.colorFormat == Format::Undefined && desc.depthFormat == Format::Undefined)
        {
            VLX_ERROR("Failed to create graphics pipeline: colorFormat and depthFormat are both undefined");
            return VK_NULL_HANDLE;
        }

        const VkDevice device = m_context.getDevice();
        const Specialization specialization(desc.constants);
        const ShaderModule vertexShader(device, desc.vertexShader);
        const ShaderModule fragmentShader(device, desc.fragmentShader);
        const bool hasFragmentShader = !desc.fragmentShader.empty();

        if(!m_graphicsLayout || !vertexShader.get() || (hasFragmentShader && !fragmentShader.get()))
        {
            VLX_ERROR("Failed to create graphics pipeline: a shader is missing");
            return VK_NULL_HANDLE;
        }

        const VkPipelineShaderStageCreateInfo stages[]
        {
            makeStage(VK_SHADER_STAGE_VERTEX_BIT, vertexShader, specialization),
            makeStage(VK_SHADER_STAGE_FRAGMENT_BIT, fragmentShader, specialization)
        };

        VkVertexInputBindingDescription binding{};
        binding.stride = desc.vertexStride;
        binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

        std::vector<VkVertexInputAttributeDescription> attributes;

        for(const VertexAttribute& attribute : desc.vertexAttributes)
            attributes.push_back({attribute.location, 0, toVkVertexFormat(attribute.format), attribute.offset});

        VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};

        if(desc.vertexStride > 0)
        {
            vertexInput.vertexBindingDescriptionCount = 1;
            vertexInput.pVertexBindingDescriptions = &binding;
            vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
            vertexInput.pVertexAttributeDescriptions = attributes.data();
        }

        VkPipelineInputAssemblyStateCreateInfo inputAssembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount = 1;
        viewport.scissorCount = 1;

        const bool hasDepthBias = desc.depthBiasConstant != 0.0f || desc.depthBiasSlope != 0.0f;

        VkPipelineRasterizationStateCreateInfo rasterization{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rasterization.depthClampEnable = desc.depthClamp ? VK_TRUE : VK_FALSE;
        rasterization.polygonMode = VK_POLYGON_MODE_FILL;
        rasterization.cullMode = toVkCullMode(desc.cullMode);
        rasterization.depthBiasEnable = hasDepthBias ? VK_TRUE : VK_FALSE;
        rasterization.depthBiasConstantFactor = desc.depthBiasConstant;
        rasterization.depthBiasSlopeFactor = desc.depthBiasSlope;
        rasterization.lineWidth = 1.0f;

        VkPipelineMultisampleStateCreateInfo multisampling{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        const bool hasDepth = desc.depthFormat != Format::Undefined;

        VkPipelineDepthStencilStateCreateInfo depthStencil{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depthStencil.depthTestEnable = hasDepth && desc.depthTest ? VK_TRUE : VK_FALSE;
        depthStencil.depthWriteEnable = hasDepth && desc.depthWrite ? VK_TRUE : VK_FALSE;
        depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
        depthStencil.maxDepthBounds = 1.0f;

        std::vector<VkFormat> colorFormats;

        if(desc.colorFormat != Format::Undefined)
            colorFormats.push_back(toVkFormat(desc.colorFormat));

        for(const Format format : desc.extraColorFormats)
            colorFormats.push_back(toVkFormat(format));

        const std::vector<VkPipelineColorBlendAttachmentState> blendAttachments(colorFormats.size(), toVkBlendAttachment(desc.blendMode));

        VkPipelineColorBlendStateCreateInfo colorBlending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        colorBlending.logicOp = VK_LOGIC_OP_COPY;
        colorBlending.attachmentCount = static_cast<uint32_t>(blendAttachments.size());
        colorBlending.pAttachments = blendAttachments.data();

        constexpr VkDynamicState k_dynamicStates[]
        {
            VK_DYNAMIC_STATE_VIEWPORT,
            VK_DYNAMIC_STATE_SCISSOR,
            VK_DYNAMIC_STATE_FRONT_FACE,
            VK_DYNAMIC_STATE_CULL_MODE
        };

        VkPipelineDynamicStateCreateInfo dynamicState{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamicState.dynamicStateCount = static_cast<uint32_t>(std::size(k_dynamicStates));
        dynamicState.pDynamicStates = k_dynamicStates;

        VkPipelineRenderingCreateInfo renderingInfo{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        renderingInfo.colorAttachmentCount = static_cast<uint32_t>(colorFormats.size());
        renderingInfo.pColorAttachmentFormats = colorFormats.data();
        renderingInfo.depthAttachmentFormat = toVkFormat(desc.depthFormat);
        renderingInfo.stencilAttachmentFormat = VK_FORMAT_UNDEFINED;

        VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        info.pNext = &renderingInfo;
        info.stageCount = hasFragmentShader ? 2 : 1;
        info.pStages = stages;
        info.pVertexInputState = &vertexInput;
        info.pInputAssemblyState = &inputAssembly;
        info.pViewportState = &viewport;
        info.pRasterizationState = &rasterization;
        info.pMultisampleState = &multisampling;
        info.pDepthStencilState = &depthStencil;
        info.pColorBlendState = &colorBlending;
        info.pDynamicState = &dynamicState;
        info.layout = m_graphicsLayout;
        info.basePipelineIndex = -1;

        VkPipeline pipeline{VK_NULL_HANDLE};

        if(VkResult result = vkCreateGraphicsPipelines(device, m_cache.get(), 1, &info, nullptr, &pipeline); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to create graphics pipeline: {}", vkResultToString(result));
            return VK_NULL_HANDLE;
        }

        return pipeline;
    }

    VkPipeline PipelineBuilder::create(const ComputePipelineDesc& desc) const
    {
        const VkDevice device = m_context.getDevice();
        const Specialization specialization(desc.constants);
        const ShaderModule shader(device, desc.shader);

        if(!m_computeLayout || !shader.get())
        {
            VLX_ERROR("Failed to create compute pipeline: the shader is missing");
            return VK_NULL_HANDLE;
        }

        VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        info.stage = makeStage(VK_SHADER_STAGE_COMPUTE_BIT, shader, specialization);
        info.layout = m_computeLayout;
        info.basePipelineIndex = -1;

        VkPipeline pipeline{VK_NULL_HANDLE};

        if(VkResult result = vkCreateComputePipelines(device, m_cache.get(), 1, &info, nullptr, &pipeline); result != VK_SUCCESS)
        {
            VLX_ERROR("Failed to create compute pipeline: {}", vkResultToString(result));
            return VK_NULL_HANDLE;
        }

        return pipeline;
    }
} //namespace vlx::gpu::vk
