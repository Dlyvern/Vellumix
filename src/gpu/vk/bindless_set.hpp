#ifndef VLX_GPU_VK_BINDLESS_SET_HPP
#define VLX_GPU_VK_BINDLESS_SET_HPP

#include "context.hpp"

#include <array>
#include <cstdint>
#include <memory>

namespace vlx::gpu::vk
{
    class BindlessSet
    {
    public:
        static constexpr uint32_t k_maxTextures = 16384;

        enum class SamplerSlot : uint32_t
        {
            LinearRepeat,
            LinearClamp,
            NearestClamp,
            DepthCompare,
            LinearRepeatSideways,
            LinearRepeatUpDown,
            Count
        };

        static std::unique_ptr<BindlessSet> create(Context& context);
        ~BindlessSet();
        BindlessSet(const BindlessSet&) = delete;
        BindlessSet& operator=(const BindlessSet&) = delete;

        VkDescriptorSetLayout getLayout() const;
        VkDescriptorSet getSet() const;
        void setTexture(uint32_t index, VkImageView view); // one slot
        void setImage(uint32_t index, VkImageView view);
        void fill(VkImageView view); // every slot, used once at startup

    private:
        explicit BindlessSet(Context& context); // throws on failure, cleans up first

        void init();
        void createSamplers();
        void destroy();

        Context& m_context;
        VkDescriptorSetLayout m_layout{VK_NULL_HANDLE};
        VkDescriptorPool m_pool{VK_NULL_HANDLE};
        VkDescriptorSet m_set{VK_NULL_HANDLE};
        std::array<VkSampler, static_cast<size_t>(SamplerSlot::Count)> m_samplers{};
    };
} //namespace vlx::gpu::vk

#endif //VLX_GPU_VK_BINDLESS_SET_HPP