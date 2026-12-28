set(engine_dir ${PROJECT_SOURCE_DIR}/engine)
set(editor_dir ${PROJECT_SOURCE_DIR}/editor)

add_executable(vellumix_tests
    main.cpp
    scene_tests.cpp
    math_tests.cpp
    events_tests.cpp
    input_tests.cpp
    history_tests.cpp
    file_tests.cpp
    physics_tests.cpp
    ${engine_dir}/src/entity.cpp
    ${engine_dir}/src/json_number.cpp
    ${engine_dir}/src/physics_runner.cpp
    ${engine_dir}/src/scene.cpp
    ${engine_dir}/src/simulation.cpp
    ${engine_dir}/src/world.cpp
    ${engine_dir}/src/assets/asset_id.cpp
    ${engine_dir}/src/assets/asset_meta.cpp
    ${engine_dir}/src/components/transform.cpp
    ${engine_dir}/src/events/events.cpp
    ${engine_dir}/src/input/game_input.cpp
    ${engine_dir}/src/input/input_map.cpp
    ${engine_dir}/src/script/script_registry.cpp
    ${engine_dir}/src/script/script_runner.cpp
    ${editor_dir}/src/settings_json.cpp
    ${editor_dir}/src/history/history.cpp
    ${editor_dir}/src/history/parent_change.cpp
    ${editor_dir}/src/history/transform_change.cpp
    ${editor_dir}/src/tools/base64.cpp
    ${editor_dir}/src/tools/json_convert.cpp
    ${editor_dir}/src/tools/tool_result.cpp
)

target_include_directories(vellumix_tests PRIVATE ${engine_dir}/include ${engine_dir}/src ${editor_dir}/include)

target_link_libraries(vellumix_tests PRIVATE vellumix::core vellumix::math vellumix::platform vellumix::physics vellumix::project nlohmann_json::nlohmann_json doctest)

add_custom_target(vellumix_run_tests COMMAND vellumix_tests USES_TERMINAL VERBATIM)
