#include "vellumix/gpu/pipeline.hpp"
#include "vellumix/gpu/shader.hpp"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vlx::tests
{
    using gpu::ComputePipelineDesc;
    using gpu::GraphicsPipelineDesc;
    using gpu::Shader;

    static GraphicsPipelineDesc makePipeline()
    {
        GraphicsPipelineDesc pipeline;
        pipeline.vertexShader = Shader({1, 2, 3});
        pipeline.fragmentShader = Shader({4, 5, 6});
        pipeline.vertexStride = 20;
        pipeline.vertexAttributes = {{.location = 0, .format = gpu::VertexFormat::UInt3, .offset = 0}};
        pipeline.colorFormat = gpu::Format::RGBA16Sfloat;
        pipeline.extraColorFormats = {gpu::Format::RG16Sfloat};
        pipeline.depthFormat = gpu::Format::D32Sfloat;
        pipeline.constants = {{1, 1}};
        return pipeline;
    }

    static size_t hash(const GraphicsPipelineDesc& pipeline)
    {
        return std::hash<GraphicsPipelineDesc>{}(pipeline);
    }

    TEST_CASE("Pipelines: a shader is known by its content")
    {
        const std::vector<uint32_t> code{0x07230203, 10, 20, 30};
        const Shader shader(code);
        const Shader copy = shader;
        const Shader sameContent(code);

        CHECK(copy == shader);
        CHECK(copy.getCode().data() == shader.getCode().data());
        CHECK(sameContent == shader);
        CHECK(sameContent.getId() == shader.getId());
        CHECK(std::vector<uint32_t>(shader.getCode().begin(), shader.getCode().end()) == code);

        CHECK(Shader({0x07230203, 10, 20, 31}) != shader);
        CHECK(Shader({0x07230203, 20, 10, 30}) != shader);
        CHECK(Shader({0x07230203, 10, 20}) != shader);
        CHECK(Shader({0}) != Shader({0, 0}));
    }

    TEST_CASE("Pipelines: a shader without code is empty")
    {
        const Shader none;
        const Shader noCode(std::vector<uint32_t>{});

        CHECK(none.empty());
        CHECK(noCode.empty());
        CHECK(none == noCode);
        CHECK(none.getCode().empty());
        CHECK_FALSE(Shader({0}).empty());
        CHECK(Shader({0}) != none);
    }

    TEST_CASE("Pipelines: small changes in the code give a new number")
    {
        constexpr uint32_t k_words = 64;
        constexpr uint32_t k_bits = 32;

        std::vector<uint32_t> code(k_words, 0);
        std::unordered_set<uint64_t> ids{Shader(code).getId()};

        for(uint32_t word = 0; word < k_words; ++word)
        {
            for(uint32_t bit = 0; bit < k_bits; ++bit)
            {
                code[word] = 1u << bit;
                ids.insert(Shader(code).getId());
            }

            code[word] = 0;
        }

        CHECK(ids.size() == k_words * k_bits + 1);
    }

    TEST_CASE("Pipelines: equal descriptions are found, every changed value is a new pipeline")
    {
        const GraphicsPipelineDesc original = makePipeline();
        CHECK(original == makePipeline());
        CHECK(hash(original) == hash(makePipeline()));

        std::vector<GraphicsPipelineDesc> changed(15, original);
        changed[0].vertexShader = Shader({1, 2, 4});
        changed[1].fragmentShader = {};
        changed[2].vertexStride = 24;
        changed[3].vertexAttributes[0].offset = 4;
        changed[4].vertexAttributes.clear();
        changed[5].colorFormat = gpu::Format::RGBA8Unorm;
        changed[6].extraColorFormats.push_back(gpu::Format::R8Unorm);
        changed[7].depthFormat = gpu::Format::Undefined;
        changed[8].cullMode = gpu::CullMode::Back;
        changed[9].blendMode = gpu::BlendMode::Tinted;
        changed[10].depthTest = false;
        changed[11].depthWrite = false;
        changed[12].depthClamp = true;
        changed[13].depthBiasSlope = 1.5f;
        changed[14].constants = {{1, 0}};

        std::unordered_map<GraphicsPipelineDesc, size_t> known{{original, changed.size()}};
        std::unordered_set<size_t> hashes{hash(original)};

        for(size_t i = 0; i < changed.size(); ++i)
        {
            CHECK(known.try_emplace(changed[i], i).second);
            hashes.insert(hash(changed[i]));
        }

        CHECK(hashes.size() == changed.size() + 1);
        CHECK(known.at(makePipeline()) == changed.size());

        for(size_t i = 0; i < changed.size(); ++i)
            CHECK(known.at(changed[i]) == i);
    }

    TEST_CASE("Pipelines: a depth bias of minus zero is the same pipeline")
    {
        GraphicsPipelineDesc pipeline = makePipeline();
        pipeline.depthBiasConstant = -0.0f;

        CHECK(pipeline == makePipeline());
        CHECK(hash(pipeline) == hash(makePipeline()));
    }

    TEST_CASE("Pipelines: compute descriptions are found by shader and constants")
    {
        const ComputePipelineDesc pipeline{.shader = Shader({7, 8}), .constants = {{0, 2}}};
        const std::unordered_map<ComputePipelineDesc, int> known{{pipeline, 1}};

        CHECK(known.contains({.shader = Shader({7, 8}), .constants = {{0, 2}}}));
        CHECK_FALSE(known.contains({.shader = Shader({7, 8}), .constants = {{0, 3}}}));
        CHECK_FALSE(known.contains({.shader = Shader({8, 7}), .constants = {{0, 2}}}));
    }

    TEST_CASE("Pipelines: a pipeline tells which shaders it uses")
    {
        GraphicsPipelineDesc pipeline = makePipeline();
        CHECK(pipeline.uses(Shader({1, 2, 3})));
        CHECK(pipeline.uses(Shader({4, 5, 6})));
        CHECK_FALSE(pipeline.uses(Shader({7, 8, 9})));

        pipeline.fragmentShader = {};
        CHECK_FALSE(pipeline.uses(Shader()));

        const ComputePipelineDesc compute{.shader = Shader({7, 8, 9})};
        CHECK(compute.uses(Shader({7, 8, 9})));
        CHECK_FALSE(compute.uses(Shader()));
    }
} //namespace vlx::tests
