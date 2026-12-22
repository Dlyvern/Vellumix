add_executable(vellumix_editor
    main.cpp
    stb_image.cpp
)

target_link_libraries(vellumix_editor PRIVATE vellumix::platform vellumix::gpu vellumix::graph vellumix::math vellumix::engine stb_image)

vlx_compile_shaders(vellumix_editor
    shaders/static_mesh.vert
    shaders/static_mesh.frag
)
