#include "sgl/sgl.hpp"

#include <array>
#include <span>

using namespace gl;
using namespace sgl;

auto main() -> i32 {
  // Default: 4x-MSAA.
  if (auto created = CreateMainWindow(1280, 720, "Basic - Drawing",48); !created) {
    SLOGE("Window {} {}", static_cast<int>(created.error().code), created.error().message);
    return EXIT_FAILURE;
  }

  glClearColor(0.8f, 0.8f, 0.8f, 1.0f);

  // Catmull-Rom-Spline: alle Stuetzpunkte liegen auf der Kurve.
  const std::array<vec2, 5> spline = {{
    {160.0f, 520.0f}, {400.0f, 240.0f}, {640.0f, 520.0f},
    {880.0f, 240.0f}, {1120.0f, 520.0f},
}};

  // Kubische Bezier-Kette: 1 + 3n Punkte (Start, K1, K2, Ende, ...).
  // Die Kontrollpunkte liegen ausserhalb der Kurve.
  constexpr std::array<vec2, 4> bezier = {{
    {160.0f, 620.0f}, {200.0f, 340.0f}, {680.0f, 340.0f}, {680.0f, 620.0f},
}};
  while (!WindowShouldClose()) {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    PollEvents();

    BeginBatch2d();
    
    DrawCatmullRomSpline(std::span<const vec2>(spline), RED, 5.0f);

    DrawBezierSpline(std::span<const vec2>(bezier), GREEN, 3.0f);
    // Kontrollpunkte als schwarze Kreise.
    for (const vec2& point : spline) {
      DrawCircle(point, 5.0f, BLACK);
    }
    for (const vec2& point : bezier) {
      DrawCircle(point, 5.0f, BLACK);
    }
    EndBatch2d();
    BeginRender2d();
    EndRender2d();

    SwapBuffers();
  }

  CloseWindow();
  Terminate();
}
