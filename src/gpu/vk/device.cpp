#include "vellumix/gpu/device.hpp"
#include <exception>
#include <iostream>
#include <memory>

#include "device_impl.hpp"

namespace vlx::gpu
{
    Device::Device(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

    Device::~Device() = default;

    std::unique_ptr<Device> Device::create(const DeviceDesc& desc)
    {
        vk::ContextDesc contextDesc;
        contextDesc.useValidation = desc.useValidation;

        auto context = vk::Context::create(contextDesc);
        
        if (!context)
            return nullptr;

        auto texturePool = std::make_unique<vk::TexturePool>(*context);

        auto impl = std::make_unique<Impl>();
        impl->context = std::move(context);
        impl->texturePool = std::move(texturePool);

        return std::unique_ptr<Device>(new Device(std::move(impl)));
    }
} //namespace vlx::gpu