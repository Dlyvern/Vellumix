#ifndef VLX_GPU_VK_DEVICE_IMPL_HPP
#define VLX_GPU_VK_DEVICE_IMPL_HPP

#include <memory>

#include "vellumix/gpu/device.hpp"

#include "context.hpp"
#include "background_memory.hpp"
#include "pipeline_pool.hpp"
#include "texture_pool.hpp"
#include "buffer_pool.hpp"
#include "bindless_set.hpp"
#include "deletion_queue.hpp"
#include "uploader.hpp"

namespace vlx::gpu
{
    struct Device::Impl
    {
        ~Impl();

        std::unique_ptr<vk::Context> context{nullptr};
        std::unique_ptr<vk::Uploader> uploader{nullptr};
        std::unique_ptr<vk::DeletionQueue> deletions{nullptr};
        std::unique_ptr<vk::BackgroundMemory> backgroundMemory{nullptr};
        std::unique_ptr<vk::BindlessSet> bindlessSet{nullptr};
        std::unique_ptr<vk::TexturePool> texturePool{nullptr};
        std::unique_ptr<vk::PipelinePool> pipelinePool{nullptr};
        std::unique_ptr<vk::BufferPool> bufferPool{nullptr};
    };
} //namespace vlx::gpu

#endif //VLX_GPU_VK_DEVICE_IMPL_HPP
