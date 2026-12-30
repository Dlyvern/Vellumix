#ifndef VLX_ENGINE_SCENE_TEXT_HPP
#define VLX_ENGINE_SCENE_TEXT_HPP

#include "engine/cell_info.hpp"
#include "engine/cell_place.hpp"

#include <map>
#include <string>

namespace vlx::engine
{
    struct CellText
    {
        CellInfo info;
        std::string text;
        bool knowsBounds{true};
    };

    struct SceneText
    {
        std::string main;
        std::map<CellPlace, CellText> cells;
    };
} //namespace vlx::engine

#endif //VLX_ENGINE_SCENE_TEXT_HPP
