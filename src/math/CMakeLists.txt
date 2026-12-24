add_library(vellumix_math INTERFACE)
add_library(vellumix::math ALIAS vellumix_math)

target_include_directories(vellumix_math INTERFACE ${PROJECT_SOURCE_DIR}/include)

target_link_libraries(vellumix_math INTERFACE glm::glm)

target_compile_definitions(vellumix_math INTERFACE GLM_FORCE_DEPTH_ZERO_TO_ONE)