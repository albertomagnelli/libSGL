sgl_add_example(sgl_example_sky_dome sky_dome.cpp)
sgl_add_example(sgl_example_sky_box sky_box.cpp)

target_compile_definitions(sgl_example_sky_box PRIVATE
    SGL_SKY_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
