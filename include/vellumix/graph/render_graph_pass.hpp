#ifndef VLX_GRAPH_RENDER_GRAPH_PASS_HPP
#define VLX_GRAPH_RENDER_GRAPH_PASS_HPP

#include <functional>
#include <optional>
#include <string>

#include "vellumix/gpu/command_list.hpp"

namespace vlx::graph
{
    struct RenderGraphPass
    {
        std::string name;
        std::optional<gpu::ClearColor> clear;
        bool useDepth{true};
        std::function<void(gpu::CommandList&)> execute;
    };

} //namespace vlx::graph    

#endif //VLX_GRAPH_RENDER_GRAPH_PASS_HPP