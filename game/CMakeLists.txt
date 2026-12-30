vlx_add_program(vellumix_game src/main.cpp src/game.cpp src/player_settings.cpp)

target_link_libraries(vellumix_game_program PRIVATE vellumix::platform vellumix::gpu vellumix::graph vellumix::engine)

target_compile_definitions(vellumix_game_program PRIVATE VLX_GAME_ENGINE_VERSION="${PROJECT_VERSION}")

vlx_add_game_files(vellumix_game_program)

if(MSVC)
    target_link_options(vellumix_game_program PRIVATE $<$<CONFIG:Release>:/SUBSYSTEM:WINDOWS> $<$<CONFIG:Release>:/ENTRY:mainCRTStartup>)
endif()
