#include "pipeline_pool.hpp"
#include "vellumix/core/log.hpp"
#include "vk/context.hpp"
#include "vk/vk_errors.hpp"
#include "vk/vk_format.hpp"
#include <cstddef>
#include <vulkan/vulkan_core.h>

namespace vlx::gpu::vk
{
    PipelinePool::PipelinePool(Context& context, BindlessSet& bindless, DeletionQueue& deletions)
        : m_context(context), m_bindless(bindless), m_deletions(deletions)
    {

    }

    PipelinePool::~PipelinePool()
    {
        forEach([this](PipelineSlot& slot)
        {
            if (slot.pipeline)
                vkDestroyPipeline(m_context.getDevice(), slot.pipeline, nullptr);

            if (slot.layout)
                vkDestroyPipelineLayout(m_context.getDevice(), slot.layout, nullptr);
        });
    }

    PipelineSlot* PipelinePool::getOrCreate(const GraphicsPipelineDesc& desc)
    {
        for(const auto& [knownDesc, handle] : m_known)
            if(knownDesc == desc)
                return get(handle);

        auto handle = create(desc);
        m_known.emplace_back(desc, handle);

        return get(handle);
    }

    PipelineSlot* PipelinePool::getOrCreate(const ComputePipelineDesc& desc)
    {
        for(const auto& [knownDesc, handle] : m_knownCompute)
            if(knownDesc == desc)
                return get(handle);

        const PipelineHandle handle = create(desc);
        m_knownCompute.emplace_back(desc, handle);

        return get(handle);
    }

    PipelineHandle PipelinePool::create(const GraphicsPipelineDesc& desc)
    {   
        if (desc.colorFormat == Format::Undefined && desc.depthFormat == Format::Undefined)
        {
            VLX_ERROR("Failed to create graphics pipeline: colorFormat and depthFormat are both undefined");
            return {};
        }

        PipelineSlot pipelineSlot{};
        VkShaderModule vertexShaderModule{VK_NULL_HANDLE};
        VkShaderModule fragmentShaderModule{VK_NULL_HANDLE};

        auto fail = [&](const char* what, VkResult result) -> PipelineHandle
        {
            VLX_ERROR("{}: {}", what, vkResultToString(result));

            vkDestroyShaderModule(m_context.getDevice(), vertexShaderModule, nullptr);
            vkDestroyShaderModule(m_context.getDevice(), fragmentShaderModule, nullptr);
            vkDestroyPipelineLayout(m_context.getDevice(), pipelineSlot.layout, nullptr);

            return {};
        };

        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        pushRange.offset = 0;
        pushRange.size = k_pushConstantSize;

        VkDescriptorSetLayout setLayout = m_bindless.getLayout();

        VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layoutInfo.pNext = nullptr;
        layoutInfo.flags = 0;
        layoutInfo.setLayoutCount = 1;
        layoutInfo.pSetLayouts = &setLayout;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &pushRange;

        if(VkResult result = vkCreatePipelineLayout(m_context.getDevice(),
            &layoutInfo, nullptr, &pipelineSlot.layout); result != VK_SUCCESS)
            return fail("Failed to create pipeline layout", result);

        //Shaders

        std::vector<VkSpecializationMapEntry> entries;
        std::vector<uint32_t> values;

        for(int index = 0; index < desc.constants.size(); ++index)
        {
            const auto& entry = desc.constants[index];

            values.push_back(entry.value);

            uint32_t offset = index * sizeof(uint32_t);

            entries.push_back({entry.id, offset, sizeof(uint32_t)});
        }

        VkSpecializationInfo specializationInfo{};
        specializationInfo.mapEntryCount = entries.size();
        specializationInfo.pMapEntries = entries.data();
        specializationInfo.dataSize = values.size() * sizeof(uint32_t);
        specializationInfo.pData = values.data();

        VkShaderModuleCreateInfo shaderModuleCI{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        shaderModuleCI.pNext = nullptr;
        shaderModuleCI.flags = 0;

        shaderModuleCI.codeSize = desc.vertexShader.size() * sizeof(uint32_t);
        shaderModuleCI.pCode = desc.vertexShader.data();

        if(VkResult result = vkCreateShaderModule(m_context.getDevice(),
            &shaderModuleCI, nullptr, &vertexShaderModule); result != VK_SUCCESS)
            return fail("Failed to create vertex shader", result);

        const bool hasFragmentShader = !desc.fragmentShader.empty();

        if(hasFragmentShader)
        {
            shaderModuleCI.codeSize = desc.fragmentShader.size() * sizeof(uint32_t);
            shaderModuleCI.pCode = desc.fragmentShader.data();

            if(VkResult result = vkCreateShaderModule(m_context.getDevice(),
                &shaderModuleCI, nullptr, &fragmentShaderModule); result != VK_SUCCESS)
                return fail("Failed to create fragment shader", result);
        }


        VkPipelineShaderStageCreateInfo stages[2]{};

        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vertexShaderModule;
        stages[0].pName = "main";

        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fragmentShaderModule;
        stages[1].pName = "main";

        if(!entries.empty())
        {
            stages[0].pSpecializationInfo = &specializationInfo;
            stages[1].pSpecializationInfo = &specializationInfo;
        }

        // Vertex input
        VkVertexInputBindingDescription binding{};
        binding.binding = 0;
        binding.stride = desc.vertexStride;
        binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

        std::vector<VkVertexInputAttributeDescription> attributes;

        for(const auto& attribute : desc.vertexAttributes)
            attributes.push_back({attribute.location, 0, toVkVertexFormat(attribute.format), attribute.offset});

        VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vertexInput.vertexBindingDescriptionCount = 0;
        vertexInput.pVertexBindingDescriptions = nullptr;
        vertexInput.vertexAttributeDescriptionCount = 0;
        vertexInput.pVertexAttributeDescriptions = nullptr;

        if(desc.vertexStride > 0)
        {
            vertexInput.vertexBindingDescriptionCount = 1;
            vertexInput.pVertexBindingDescriptions = &binding;
            vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
            vertexInput.pVertexAttributeDescriptions = attributes.data();
        }


        // Input assembly
        VkPipelineInputAssemblyStateCreateInfo inputAssembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        inputAssembly.primitiveRestartEnable = VK_FALSE;


        // Viewport and scissor
        VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        viewport.viewportCount = 1;
        viewport.pViewports = nullptr;
        viewport.scissorCount = 1;
        viewport.pScissors = nullptr;

        // Rasterization
        VkPipelineRasterizationStateCreateInfo rasterization{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        const bool hasDepthBias = desc.depthBiasConstant != 0.0f || desc.depthBiasSlope != 0.0f;

        rasterization.depthClampEnable = desc.depthClamp ? VK_TRUE : VK_FALSE;
        rasterization.rasterizerDiscardEnable = VK_FALSE;
        rasterization.polygonMode = VK_POLYGON_MODE_FILL;
        rasterization.cullMode = toVkCullMode(desc.cullMode);
        rasterization.depthBiasEnable = hasDepthBias ? VK_TRUE : VK_FALSE;
        rasterization.depthBiasConstantFactor = desc.depthBiasConstant;
        rasterization.depthBiasClamp = 0.0f;
        rasterization.depthBiasSlopeFactor = desc.depthBiasSlope;
        rasterization.lineWidth = 1.0f;

        // Multisampling
        VkPipelineMultisampleStateCreateInfo multisampling{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        multisampling.sampleShadingEnable = VK_FALSE;
        multisampling.minSampleShading = 0.0f;
        multisampling.pSampleMask = nullptr;
        multisampling.alphaToCoverageEnable = VK_FALSE;
        multisampling.alphaToOneEnable = VK_FALSE;

        // Depth and stencil
        const bool hasDepth = desc.depthFormat != Format::Undefined;
        VkPipelineDepthStencilStateCreateInfo depthStencil{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        depthStencil.depthTestEnable = hasDepth && desc.depthTest ? VK_TRUE : VK_FALSE;
        depthStencil.depthWriteEnable = hasDepth && desc.depthWrite ? VK_TRUE : VK_FALSE;
        depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
        depthStencil.depthBoundsTestEnable = VK_FALSE;
        depthStencil.stencilTestEnable = VK_FALSE;
        depthStencil.front = {};
        depthStencil.back = {};
        depthStencil.minDepthBounds = 0.0f;
        depthStencil.maxDepthBounds = 1.0f;

        std::vector<VkFormat> colorFormats;

        if(desc.colorFormat != Format::Undefined)
            colorFormats.push_back(toVkFormat(desc.colorFormat));

        for(const Format format : desc.extraColorFormats)
            colorFormats.push_back(toVkFormat(format));

        // Color blend attachment
        const std::vector<VkPipelineColorBlendAttachmentState> blendAttachments(colorFormats.size(), toVkBlendAttachment(desc.blendMode));

        // Color blending
        VkPipelineColorBlendStateCreateInfo colorBlending{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        colorBlending.logicOpEnable = VK_FALSE;
        colorBlending.logicOp = VK_LOGIC_OP_COPY;
        colorBlending.attachmentCount = static_cast<uint32_t>(blendAttachments.size());
        colorBlending.pAttachments = blendAttachments.data();
        colorBlending.blendConstants[0] = 0.0f;
        colorBlending.blendConstants[1] = 0.0f;
        colorBlending.blendConstants[2] = 0.0f;
        colorBlending.blendConstants[3] = 0.0f;

        // Dynamic states
        VkDynamicState dynamicStates[] = {
            VK_DYNAMIC_STATE_VIEWPORT,
            VK_DYNAMIC_STATE_SCISSOR,
            VK_DYNAMIC_STATE_FRONT_FACE,
            VK_DYNAMIC_STATE_CULL_MODE
        };

        VkPipelineDynamicStateCreateInfo dynamicState{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dynamicState.dynamicStateCount = std::size(dynamicStates);
        dynamicState.pDynamicStates = dynamicStates;

        VkPipelineRenderingCreateInfo renderingInfo{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        renderingInfo.pNext = nullptr;
        renderingInfo.viewMask = 0;
        renderingInfo.colorAttachmentCount = static_cast<uint32_t>(colorFormats.size());
        renderingInfo.pColorAttachmentFormats = colorFormats.data();
        renderingInfo.depthAttachmentFormat = toVkFormat(desc.depthFormat);
        renderingInfo.stencilAttachmentFormat = VK_FORMAT_UNDEFINED;

        // Graphics pipeline
        VkGraphicsPipelineCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pipelineInfo.pNext = &renderingInfo;
        pipelineInfo.flags = 0;
        pipelineInfo.stageCount = hasFragmentShader ? 2 : 1;
        pipelineInfo.pStages = stages;
        pipelineInfo.pVertexInputState = &vertexInput;
        pipelineInfo.pInputAssemblyState = &inputAssembly;
        pipelineInfo.pTessellationState = nullptr;
        pipelineInfo.pViewportState = &viewport;
        pipelineInfo.pRasterizationState = &rasterization;
        pipelineInfo.pMultisampleState = &multisampling;
        pipelineInfo.pDepthStencilState = &depthStencil;
        pipelineInfo.pColorBlendState = &colorBlending;
        pipelineInfo.pDynamicState = &dynamicState;
        pipelineInfo.layout = pipelineSlot.layout;
        pipelineInfo.renderPass = VK_NULL_HANDLE;
        pipelineInfo.subpass = 0;
        pipelineInfo.basePipelineHandle = VK_NULL_HANDLE;
        pipelineInfo.basePipelineIndex = -1;
        
        //TODO add cache
        if(VkResult result = vkCreateGraphicsPipelines(
            m_context.getDevice(), VK_NULL_HANDLE,
            1, &pipelineInfo,
            nullptr, &pipelineSlot.pipeline); result != VK_SUCCESS)
            return fail("Failed to create graphics pipeline", result);

        vkDestroyShaderModule(m_context.getDevice(), vertexShaderModule, nullptr);
        vkDestroyShaderModule(m_context.getDevice(), fragmentShaderModule, nullptr);

        return add(pipelineSlot);
    }

    PipelineHandle PipelinePool::create(const ComputePipelineDesc& desc)
    {
        if(desc.shader.empty())
        {
            VLX_ERROR("Failed to create compute pipeline: there is no shader");
            return {};
        }

        PipelineSlot pipelineSlot{};
        VkShaderModule shaderModule{VK_NULL_HANDLE};

        auto fail = [&](const char* what, VkResult result) -> PipelineHandle
        {
            VLX_ERROR("{}: {}", what, vkResultToString(result));

            vkDestroyShaderModule(m_context.getDevice(), shaderModule, nullptr);
            vkDestroyPipelineLayout(m_context.getDevice(), pipelineSlot.layout, nullptr);

            return {};
        };

        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        pushRange.size = k_pushConstantSize;

        const VkDescriptorSetLayout setLayout = m_bindless.getLayout();

        VkPipelineLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        layoutInfo.setLayoutCount = 1;
        layoutInfo.pSetLayouts = &setLayout;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &pushRange;

        if(VkResult result = vkCreatePipelineLayout(m_context.getDevice(), &layoutInfo, nullptr, &pipelineSlot.layout); result != VK_SUCCESS)
            return fail("Failed to create compute pipeline layout", result);

        VkShaderModuleCreateInfo shaderModuleCI{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        shaderModuleCI.codeSize = desc.shader.size() * sizeof(uint32_t);
        shaderModuleCI.pCode = desc.shader.data();

        if(VkResult result = vkCreateShaderModule(m_context.getDevice(), &shaderModuleCI, nullptr, &shaderModule); result != VK_SUCCESS)
            return fail("Failed to create compute shader", result);

        std::vector<VkSpecializationMapEntry> entries;

        for(size_t i = 0; i < desc.constants.size(); ++i)
            entries.push_back({desc.constants[i].id, static_cast<uint32_t>(i * sizeof(SpecializationConstant) + offsetof(SpecializationConstant, value)), sizeof(uint32_t)});

        VkSpecializationInfo specializationInfo{};
        specializationInfo.mapEntryCount = static_cast<uint32_t>(entries.size());
        specializationInfo.pMapEntries = entries.data();
        specializationInfo.dataSize = desc.constants.size() * sizeof(SpecializationConstant);
        specializationInfo.pData = desc.constants.data();

        VkComputePipelineCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pipelineInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        pipelineInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        pipelineInfo.stage.module = shaderModule;
        pipelineInfo.stage.pName = "main";
        pipelineInfo.stage.pSpecializationInfo = &specializationInfo;
        pipelineInfo.layout = pipelineSlot.layout;
        pipelineInfo.basePipelineIndex = -1;

        if(VkResult result = vkCreateComputePipelines(m_context.getDevice(), VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipelineSlot.pipeline); result != VK_SUCCESS)
            return fail("Failed to create compute pipeline", result);

        vkDestroyShaderModule(m_context.getDevice(), shaderModule, nullptr);

        return add(pipelineSlot);
    }

    void PipelinePool::destroy(PipelineHandle handle)
    {
        const PipelineSlot* slot = get(handle);

        if(!slot)
            return;

        m_deletions.add([device = m_context.getDevice(), pipeline = slot->pipeline, layout = slot->layout]
        {
            vkDestroyPipeline(device, pipeline, nullptr);
            vkDestroyPipelineLayout(device, layout, nullptr);
        });

        remove(handle);
    }
} //namespace vlx::gpu::vk
