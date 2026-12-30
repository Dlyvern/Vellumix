#include "player_settings.hpp"

#include <format>
#include <utility>

namespace vlx::game
{
    engine::SettingsLayers openPlayerSettings(const std::string& gameName, engine::SettingsFile gameSettings, const std::filesystem::path& playerFile)
    {
        constexpr const char* k_explanation = R"(; Settings of {} on this computer. They are only for you.
;
; default = what the game chose for you.
; To choose yourself, write another value after the =. Lines with ; are only explanations.
; A mistake breaks nothing: the default is used, and the log of the game names the line.
; Delete this file to reset everything. The game reads it when it starts.
;
; Slow PC? Start with overall = low.
)";

        const engine::SettingsLayers untouched(gameSettings, engine::SettingsFile(engine::SettingsLayer::Player, {}, {}));

        engine::SettingsFile player(engine::SettingsLayer::Player, playerFile, std::format(k_explanation, gameName));
        player.setDefaults("This game", untouched.getSettings());
        player.create();
        player.load();
        return {std::move(gameSettings), std::move(player)};
    }
} //namespace vlx::game
