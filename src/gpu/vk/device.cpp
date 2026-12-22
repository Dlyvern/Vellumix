#include "vellumix/gpu/device.hpp"
#include <memory>

#include "device_impl.hpp"
#include "vk/bindless_set.hpp"
#include "vk/buffer_pool.hpp"
#include "vk/pipeline_pool.hpp"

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

        auto bindlessSet = vk::BindlessSet::create(*context);

        if(!bindlessSet)
            return nullptr;

        auto texturePool = std::make_unique<vk::TexturePool>(*context, *bindlessSet);

        if(!texturePool->createDefaultTexture())
            return nullptr;

        auto pipelinePool = std::make_unique<vk::PipelinePool>(*context, *bindlessSet);
        auto bufferPool = std::make_unique<vk::BufferPool>(*context);

        auto impl = std::make_unique<Impl>();
        impl->context = std::move(context);
        impl->bindlessSet = std::move(bindlessSet);
        impl->texturePool = std::move(texturePool);
        impl->pipelinePool = std::move(pipelinePool);
        impl->bufferPool = std::move(bufferPool);

        return std::unique_ptr<Device>(new Device(std::move(impl)));
    }
} //namespace vlx::gpu