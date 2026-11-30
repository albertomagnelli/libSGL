add_executable(sgl_tests
    test_sgl.cpp
    test_gamepad_mapping.cpp
    test_logger.cpp
    test_image.cpp
    test_font.cpp
    test_meshfont.cpp
    test_shader_texture.cpp
    test_color_geometry.cpp
    test_material.cpp
    test_meshvertex.cpp
    test_model.cpp
    test_obj.cpp
    test_input.cpp
    test_input_state.cpp
    test_camera.cpp
    test_app.cpp
    test_physics.cpp
    test_resources.cpp
    test_postprocess.cpp
    test_glstate.cpp
    test_textlayout.cpp
    test_tilemap.cpp
    test_window_functions.cpp
    test_noise.cpp
    test_collision_animatedsprite.cpp
    test_audio.cpp
    test_audio_mixer.cpp
    test_framebuffer.cpp
    test_render3d.cpp
    test_sky.cpp
    test_framegraph.cpp
    test_renderqueue.cpp
    test_ecs.cpp
    test_transform.cpp
    test_scene.cpp
    test_system.cpp
    test_render_components.cpp
    test_render_system.cpp
    test_render_sort.cpp
    test_inputmap.cpp
    test_audio_system.cpp
    test_physics_system.cpp
    test_tilemap_collider.cpp
    test_animator.cpp
    test_prefab.cpp
    test_particles.cpp
    test_sprite_atlas.cpp
    test_text2d.cpp
    test_ui_system.cpp
    test_umbrella.cpp
    test_umbrella_graphics.cpp
    test_umbrella_engine.cpp
    test_scene_serialize.cpp
    test_shader_cache.cpp
    test_model_arena.cpp
    test_events.cpp
)

target_link_libraries(sgl_tests PRIVATE sgl::sgl sgl_catch2)
target_compile_features(sgl_tests PRIVATE cxx_std_23)
target_include_directories(sgl_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_compile_definitions(sgl_tests PRIVATE
    SGL_TEST_AUDIO_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/../examples/audio/resources"
    SGL_TEST_MODEL_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/../examples/model/resources")

add_test(NAME sgl_tests COMMAND sgl_tests)
