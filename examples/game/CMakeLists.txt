sgl_add_example(sgl_example_game_template game_template.cpp)
sgl_add_example(sgl_example_physics_playground physics_playground.cpp)
sgl_add_example(sgl_example_resource_demo resource_demo.cpp)
sgl_add_example(sgl_example_ui_tilemap_demo ui_tilemap_demo.cpp)
target_compile_definitions(sgl_example_resource_demo PRIVATE
    SGL_GAME_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
target_compile_definitions(sgl_example_ui_tilemap_demo PRIVATE
    SGL_GAME_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
