#ifndef VLX_GPU_COMMAND_LIST_HPP
#define VLX_GPU_COMMAND_LIST_HPP

#include <cstdint>
#include <memory>

#include "texture.hpp"
#include "pipeline.hpp"
#include "buffer.hpp"

namespace vlx::gpu
{
    struct ClearColor 
    { 
        float r{0};
        float g{0};
        float b{0};
        float a{1};
    };

    class CommandList
    {
    public:
        struct Impl;
        explicit CommandList(std::unique_ptr<Impl> impl);
        ~CommandList();
        CommandList(const CommandList&) = delete;
        CommandList& operator=(const CommandList&) = delete;

        // False if rendering did not start, then do not draw or call endRendering
        [[nodiscard]] bool beginRendering(TextureHandle target, const ClearColor& clear, TextureHandle depth = {});
        void endRendering();

        void bindPipeline(const GraphicsPipelineDesc& desc);
        void draw(uint32_t vertexCount);
        void drawIndexed(uint32_t indexCount);
        void bindVertexBuffer(Buffer& buffer);
        void bindIndexBuffer(Buffer& buffer);
        void pushConstants(const void* data, uint32_t size);

        Impl& impl();

    private:
        std::unique_ptr<Impl> m_impl{nullptr};
    };
} //namespace vlx::gpu

#endif //VLX_GPU_COMMAND_LIST_HPP