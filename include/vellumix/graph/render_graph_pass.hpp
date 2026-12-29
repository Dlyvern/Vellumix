#ifndef VLX_GRAPH_RENDER_GRAPH_PASS_HPP
#define VLX_GRAPH_RENDER_GRAPH_PASS_HPP

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "vellumix/core/handle.hpp"
#include "vellumix/gpu/command_list.hpp"
#include "vellumix/gpu/format.hpp"
#include "vellumix/gpu/texture.hpp"

namespace vlx::graph
{
    using TargetHandle = core::Handle<struct TargetTag>;
    using PassGroupHandle = core::Handle<struct PassGroupTag>;

    struct TargetDesc
    {
        std::string name;
        gpu::Format format{gpu::Format::Undefined};
        gpu::Extent2D extent;
        TargetHandle sizeOf;
        bool storage{false};
    };

    struct RenderGraphPass
    {
        std::string name;
        TargetHandle color;
        TargetHandle depth;
        bool keepDepth{false};
        std::optional<gpu::ClearColor> clear;
        std::vector<TargetHandle> reads;
        std::function<void(gpu::CommandList&)> execute;
    };

} //namespace vlx::graph    

#endif //VLX_GRAPH_RENDER_GRAPH_PASS_HPP