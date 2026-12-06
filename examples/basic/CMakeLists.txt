set(SGL_Basic_EXAMPLES
        window
        input_keyboard
        input_gamepad
        drawing_default_batch
        drawing_static_batch
)

foreach(example IN LISTS SGL_Basic_EXAMPLES)
    set(target "sgl_basic_${example}")
    add_executable(${target} ${example}.cpp)
    target_link_libraries(${target} PRIVATE sgl::sgl)
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(${target} PRIVATE
            SGL_AUDIO_RESOURCES="${CMAKE_CURRENT_SOURCE_DIR}/resources")
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endforeach()