#ifndef VLX_GPU_TEXTURE_HPP
#define VLX_GPU_TEXTURE_HPP

#include "vellumix/core/handle.hpp"

#include "format.hpp"
#include "device.hpp"

#include <cstdint>
#include <memory>

namespace vlx::gpu
{
    //TODO move it from here
    struct Extent2D
    {
        uint32_t width{0};
        uint32_t height{0};

        bool operator==(const Extent2D&) const = default;
    };

    enum class TextureUsage
    {
        ColorTarget,
        StorageColorTarget,
        DepthTarget,
        SampledDepthTarget,
        Sampled
    };

    enum class TextureState
    {
        ColorTarget,
        DepthTarget,
        Sampled,
        ComputeWrite
    };

    struct TextureDesc
    {
        Format format{Format::Undefined};
        Extent2D extent;
        TextureUsage usage{TextureUsage::ColorTarget};
        uint32_t mipLevels{1};
        const void* data{nullptr};
    };

    using TextureHandle = core::Handle<struct TextureTag>;

    class TextureMemory
    {
    public:
        static std::unique_ptr<TextureMemory> create(Device& device, const TextureDesc& desc);
        ~TextureMemory();
        TextureMemory(const TextureMemory&) = delete;
        TextureMemory& operator=(const TextureMemory&) = delete;

        struct Impl;
        Impl& impl();

    private:
        explicit TextureMemory(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };

    class Texture
    {
    public:
        static std::unique_ptr<Texture> create(Device& device, const TextureDesc& desc, std::unique_ptr<TextureMemory> memory = nullptr);
        ~Texture();

        TextureHandle getHandle() const;
        uint32_t getIndex() const;
        bool update(const void* data);
        bool uploadNextPart(const void* data, uint64_t maxBytes);
        uint64_t getMissingBytes() const;
        Texture(const Texture&) = delete;
        Texture& operator=(const Texture&) = delete;

        struct Impl;
        Impl& impl();

    private:
        explicit Texture(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };

} //namespace vlx::gpu

#endif //VLX_GPU_TEXTURE_HPP
