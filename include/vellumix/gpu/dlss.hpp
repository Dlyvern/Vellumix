#ifndef VLX_GPU_DLSS_HPP
#define VLX_GPU_DLSS_HPP

#include <cstdint>
#include <memory>

#include "command_list.hpp"
#include "device.hpp"
#include "texture.hpp"

namespace vlx::gpu
{
    enum class DlssQuality : uint32_t
    {
        Quality,
        Balanced,
        Performance
    };

    struct DlssDesc
    {
        Extent2D renderExtent;
        Extent2D outputExtent;
        DlssQuality quality{DlssQuality::Quality};
    };

    struct DlssFrame
    {
        TextureHandle color;
        TextureHandle depth;
        TextureHandle motion;
        TextureHandle output;
        float jitterX{0.0f};
        float jitterY{0.0f};
        float motionScaleX{1.0f};
        float motionScaleY{1.0f};
        float preExposure{1.0f};
        bool reset{false};
    };

    class Dlss
    {
    public:
        static std::unique_ptr<Dlss> create(Device& device);
        ~Dlss();
        Dlss(const Dlss&) = delete;
        Dlss& operator=(const Dlss&) = delete;

        [[nodiscard]] bool prepare(CommandList& commands, const DlssDesc& desc);
        bool render(CommandList& commands, const DlssFrame& frame);
        void release();

    private:
        struct Impl;
        explicit Dlss(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };
} //namespace vlx::gpu

#endif //VLX_GPU_DLSS_HPP
