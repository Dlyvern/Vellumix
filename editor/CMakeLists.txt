add_executable(vellumix_editor
    main.cpp
)

target_link_libraries(vellumix_editor PRIVATE vellumix::platform vellumix::gpu)
