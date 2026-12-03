add_executable(sgl_example_meshfont3d meshfont_3d_example.cpp)
target_link_libraries(sgl_example_meshfont3d PRIVATE sgl::sgl)
target_include_directories(sgl_example_meshfont3d PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(sgl_example_meshfont3d_single meshfont_3d_single_example.cpp)
target_link_libraries(sgl_example_meshfont3d_single PRIVATE sgl::sgl)
target_include_directories(sgl_example_meshfont3d_single PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

set(SGL_FONT_ATLAS_EXAMPLES
        bitmap_2d_example
        sdf_2d_example
        msdf_2d_example
)

foreach(example IN LISTS SGL_FONT_ATLAS_EXAMPLES)
    string(REPLACE "_2d_example" "font2d" target_name "${example}")
    set(target "sgl_example_${target_name}")
    add_executable(${target} ${example}.cpp)
    target_link_libraries(${target} PRIVATE sgl::sgl)
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(${target} PRIVATE
            SGL_FONT_EXAMPLE_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()

add_executable(sgl_example_meshfont3d_baked mesh_3d_example.cpp)
target_link_libraries(sgl_example_meshfont3d_baked PRIVATE sgl::sgl)
target_include_directories(sgl_example_meshfont3d_baked PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(sgl_example_meshfont3d_baked PRIVATE
        SGL_FONT_EXAMPLE_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(sgl_example_meshfont3d PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(sgl_example_meshfont3d_single PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(sgl_example_meshfont3d_baked PRIVATE -Wall -Wextra -Wpedantic)
endif()
