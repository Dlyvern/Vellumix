#ifndef VLX_ENGINE_CELL_CONTENT_HPP
#define VLX_ENGINE_CELL_CONTENT_HPP

#include "engine/played_world.hpp"
#include "engine/scene.hpp"

#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace vlx::engine
{
    struct CellContent
    {
        static std::unique_ptr<CellContent> read(std::span<const std::byte> bytes, const std::string& name);

        Scene scene{"Cell"};
        std::vector<CellObject> objects;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_CELL_CONTENT_HPP
