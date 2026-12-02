add_executable(sgl_fontgen main.cpp)
target_link_libraries(sgl_fontgen PRIVATE sgl::sgl)
target_compile_features(sgl_fontgen PRIVATE cxx_std_23)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(sgl_fontgen PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(SGL_INSTALL)
    install(TARGETS sgl_fontgen
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
