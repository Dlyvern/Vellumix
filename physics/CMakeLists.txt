vlx_add_engine_library(vellumix_physics
    src/body.cpp
    src/character.cpp
    src/character_mover.cpp
    src/jolt_library.cpp
    src/jolt_shape.cpp
    src/touch_tracker.cpp
    src/world.cpp
    src/world_queries.cpp
)
add_library(vellumix::physics ALIAS vellumix_physics)

target_include_directories(vellumix_physics
    PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(vellumix_physics
    PUBLIC vellumix::core vellumix::math
    PRIVATE Jolt
)
