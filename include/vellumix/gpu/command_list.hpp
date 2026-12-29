#ifndef VLX_GPU_COMMAND_LIST_HPP
#define VLX_GPU_COMMAND_LIST_HPP

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>

#include "vellumix/gpu/types.hpp"

#include "texture.hpp"
#include "pipeline.hpp"
#include "buffer.hpp"

namespace vlx::gpu
{
    struct GpuZoneStats;

    struct ClearColor 
    { 
        float r{0};
        float g{0};
        float b{0};
        float a{1};
    };

    struct ColorAttachment
    {
        TextureHandle texture;
        std::optional<ClearColor> clear;
    };

    struct DepthAttachment
    {
        TextureHandle texture;
        bool store{false};
        bool keep{false};
    };

    enum class IndexType
    {
        Uint16,
        Uint32
    };

    struct DrawIndexedCommand
    {
        uint32_t indexCount{0};
        uint32_t instanceCount{0};
        uint32_t firstIndex{0};
        int32_t vertexOffset{0};
        uint32_t firstInstance{0};
    };

    struct DispatchCommand
    {
        uint32_t groupCountX{0};
        uint32_t groupCountY{0};
        uint32_t groupCountZ{0};
    };

    struct FrameMemory
    {
        void* data{nullptr};
        uint64_t size{0};
        BufferHandle buffer;
        uint64_t offset{0};
        uint64_t deviceAddress{0};

        bool valid() const { return data != nullptr; }
    };

    struct BufferRegion
    {
        uint64_t offset{0};
        uint64_t size{0};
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
        [[nodiscard]] bool beginRendering(TextureHandle target, const std::optional<ClearColor>& clear, const DepthAttachment& depth = {});
        [[nodiscard]] bool beginRendering(std::span<const ColorAttachment> colors, const DepthAttachment& depth = {});
        void endRendering();
        void clearDepth(const Rect2D& rect);

        void setScissor(const Rect2D& rect);
        void setViewport(const Rect2D& rect);
        void setFrontFace(FrontFace frontFace);
        void setCullMode(CullMode cullMode);

        void bindPipeline(const GraphicsPipelineDesc& desc);
        void draw(uint32_t vertexCount);
        void drawIndexed(uint32_t indexCount, uint32_t firstIndex = 0, int32_t vertexOffset = 0, uint32_t instanceCount = 1, uint32_t firstInstance = 0);
        void drawIndexedIndirect(const Buffer& commands, uint64_t offset, uint32_t drawCount);
        void drawIndexedIndirectCount(const Buffer& commands, uint64_t offset, const Buffer& counts, uint64_t countOffset, uint32_t maxDrawCount);
        void bindVertexBuffer(const Buffer& buffer);
        void bindIndexBuffer(const Buffer& buffer, IndexType indexType = IndexType::Uint32);
        void pushConstants(const void* data, uint32_t size);

        void bindPipeline(const ComputePipelineDesc& desc);
        void dispatch(uint32_t groupCountX, uint32_t groupCountY = 1, uint32_t groupCountZ = 1);
        void dispatchIndirect(const Buffer& commands, uint64_t offset);

        FrameMemory allocateFrameMemory(uint64_t size, uint64_t alignment = 16);
        uint64_t getFreeFrameMemory() const;
        void bindVertexBuffer(const FrameMemory& memory);
        void bindIndexBuffer(const FrameMemory& memory, IndexType type = IndexType::Uint32);

        void transition(TextureHandle texture, TextureState state);
        void transition(const Buffer& buffer, BufferState state);
        void copyToBuffer(TextureHandle texture, const Buffer& buffer);
        void copyToBuffer(const FrameMemory& memory, const Buffer& buffer);
        void copyToBuffer(const Buffer& source, const Buffer& buffer, std::span<const BufferRegion> regions);

        void beginGpuZone(std::string_view name, uint64_t work = 0);
        void endGpuZone();
        const GpuZoneStats* findFinishedZone(std::string_view name) const;
        float getFinishedFrameMs() const;

        Impl& impl();

    private:
        std::unique_ptr<Impl> m_impl{nullptr};
    };

    class GpuZone
    {
    public:
        GpuZone(CommandList& commands, std::string_view name, uint64_t work = 0);
        ~GpuZone();
        GpuZone(const GpuZone&) = delete;
        GpuZone& operator=(const GpuZone&) = delete;

    private:
        CommandList& m_commands;
    };
} //namespace vlx::gpu

#endif //VLX_GPU_COMMAND_LIST_HPP