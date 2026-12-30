#ifndef VLX_ENGINE_GAME_HPP
#define VLX_ENGINE_GAME_HPP

#include "engine/input/input_map.hpp"
#include "engine/script/script_registry.hpp"

namespace vlx::engine
{
    struct Game
    {
        script::ScriptRegistry& scripts;
        InputMap& input;
    };
} //namespace vlx::engine

extern "C" void registerGame(vlx::engine::Game& game);

#endif //VLX_ENGINE_GAME_HPP
