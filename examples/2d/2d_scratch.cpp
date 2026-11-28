//
// Created by ingsto on 28.11.26.
//
#include <sgl/sgl.hpp>

using namespace sgl;
using namespace gl;

auto main() -> i32 {
  std::unique_ptr<Window> window = CreateWindow(1280, 720, "2d Scratch").value();

  glClearColor(0.4,0.6,0.8,1.0);
  while (!window->isCloseRequested()) {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    PollEvents();
    SwapBuffers();
  }

  window.reset();
  Terminate();
  return 0;
}