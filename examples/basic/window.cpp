#include "sgl/sgl.hpp"

using namespace gl;
using namespace sgl;

auto main() -> i32 {
  // Default: 4x-MSAA.
  if (auto created = CreateMainWindow(1280, 720, "Basic - Window",48); !created) {
    SLOGE("Window {} {}", static_cast<int>(created.error().code), created.error().message);
    return EXIT_FAILURE;
  }

  glClearColor(0.4f, 0.6f, 0.8f, 1.0f);

  while (!WindowShouldClose()) {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    PollEvents();

    // ToDo

    SwapBuffers();
  }

  CloseWindow();
  Terminate();
}
