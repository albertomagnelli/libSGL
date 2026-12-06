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

  ivec2 position {100,100};

  while (!WindowShouldClose()) {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    PollEvents();

    if (IsKeyDown(Key::A)) position-=ivec2{10,0};
    if (IsKeyDown(Key::D)) position+=ivec2{10,0};
    if (IsKeyDown(Key::S)) position+=ivec2{0,10};
    if (IsKeyDown(Key::W)) position-=ivec2{0,10};
    if (IsKeyDown(Key::Space)) position = GetRenderSize()/2
    ;
    BeginBatch2d();
    DrawCircle(position, 25, BLUE);
    EndBatch2d();

    BeginRender2d();
    EndRender2d();
    SwapBuffers();
  }

  CloseWindow();
  Terminate();
}
