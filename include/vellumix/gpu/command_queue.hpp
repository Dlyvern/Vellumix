#ifndef VLX_GPU_COMMAND_QUEUE_HPP
#define VLX_GPU_COMMAND_QUEUE_HPP

#include "command_list.hpp"
#include "device.hpp"
#include "swapchain.hpp"
#include "stats.hpp"
#include <memory>

namespace vlx::gpu
{
    class CommandQueue
    {
    public:
        static constexpr uint32_t k_framesInFlight = 2;

        static std::unique_ptr<CommandQueue> create(Device& device);
        ~CommandQueue();
        CommandQueue(const CommandQueue&) = delete;
        CommandQueue& operator=(const CommandQueue&) = delete;

        CommandList& begin();

        //Nullptr for offscreen
        [[nodiscard]] bool submit(CommandList& commands, Swapchain* presentTo = nullptr);

        const FrameStats& getLastFrameStats() const;

    private:
        struct Impl;
        explicit CommandQueue(std::unique_ptr<Impl> impl);
        std::unique_ptr<Impl> m_impl;
    };

} //namespace vlx::gpu

#endif //VLX_GPU_COMMAND_QUEUE_HPP