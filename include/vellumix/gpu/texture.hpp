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

    class Texture
    {
    public:
        static std::unique_ptr<Texture> create(Device& device, const TextureDesc& desc);
        ~Texture();

        TextureHandle getHandle() const;
        uint32_t getIndex() const;
        bool update(const void* data);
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
