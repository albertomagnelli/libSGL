add_executable(sgl_example_3d_scratch 3d_scratch.cpp)
target_link_libraries(sgl_example_3d_scratch PRIVATE sgl::sgl)
target_include_directories(sgl_example_3d_scratch PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../common)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(sgl_example_3d_scratch PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(sgl_example_3d_shadow 3d_shadow.cpp)
target_link_libraries(sgl_example_3d_shadow PRIVATE sgl::sgl)
target_include_directories(sgl_example_3d_shadow PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../common)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(sgl_example_3d_shadow PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(sgl_example_3d_primitives 3d_primitives.cpp)
target_link_libraries(sgl_example_3d_primitives PRIVATE sgl::sgl)
target_include_directories(sgl_example_3d_primitives PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../common)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(sgl_example_3d_primitives PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(sgl_example_3d_point_lights 3d_point_lights.cpp)
target_link_libraries(sgl_example_3d_point_lights PRIVATE sgl::sgl)
target_include_directories(sgl_example_3d_point_lights PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../common)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(sgl_example_3d_point_lights PRIVATE -Wall -Wextra -Wpedantic)
endif()
