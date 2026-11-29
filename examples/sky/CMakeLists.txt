add_executable(sgl_example_sky_dome sky_dome.cpp)
target_link_libraries(sgl_example_sky_dome PRIVATE sgl::sgl)
target_include_directories(sgl_example_sky_dome PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../common)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(sgl_example_sky_dome PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(sgl_example_sky_box sky_box.cpp)
target_link_libraries(sgl_example_sky_box PRIVATE sgl::sgl)
target_include_directories(sgl_example_sky_box PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../common)
target_compile_definitions(sgl_example_sky_box PRIVATE
    SGL_SKY_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(sgl_example_sky_box PRIVATE -Wall -Wextra -Wpedantic)
endif()
