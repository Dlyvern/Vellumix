#include "engine/components/name.hpp"
#include "engine/game.hpp"

class Rename : public vlx::engine::script::Script
{
public:
    void onUpdate(float) override
    {
        entity().get<vlx::engine::components::Name>()->value = "Renamed by the library";
    }
};

void registerGame(vlx::engine::Game& game)
{
    game.scripts.add<Rename>("Rename");
    game.scripts.addMaterial("Footprint", "decals/footprint.vlxmaterial");
    game.input.addButton("Jump").bind(vlx::platform::Key::Space);
}
