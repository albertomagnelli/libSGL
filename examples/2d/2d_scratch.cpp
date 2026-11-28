//
// Created by ingsto on 28.11.26.
//
#include <sgl/sgl.hpp>

#include <array>

using namespace sgl;
using namespace gl;

auto main() -> i32 {
  std::unique_ptr<Window> window = CreateWindow(1280, 720, "2d Scratch").value();

  glClearColor(0.4f, 0.6f, 0.8f, 1.0f);

  const std::array<vec2, 6> concave = {{
      {420.0f, 120.0f}, {620.0f, 120.0f}, {620.0f, 220.0f},
      {520.0f, 220.0f}, {520.0f, 320.0f}, {420.0f, 320.0f},
  }};

  while (!WindowShouldClose()) {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Die Tiefe kommt aus der Reihenfolge: spaeter gezeichnet = vorne.
    BeginShapes();

    DrawRectangle(Rectangle{120.0f, 120.0f, 360.0f, 220.0f}, RED);
    DrawRectangle(Rectangle{260.0f, 220.0f, 360.0f, 220.0f}, GREEN);

    DrawCircle(vec2{900.0f, 360.0f}, 140.0f, BLUE);
    DrawCircle(vec2{820.0f, 300.0f}, 60.0f, YELLOW);

    DrawEllipse(vec2{400.0f, 520.0f}, 160.0f, 80.0f, ORANGE);
    DrawTriangle(vec2{600.0f, 120.0f}, vec2{760.0f, 300.0f}, vec2{440.0f, 300.0f}, MAGENTA);
    DrawPolygon(std::span<const vec2>(concave), Color{180, 120, 255, 128});

    DrawRectangleRounded(Rectangle{100.0f, 430.0f, 280.0f, 140.0f}, 0.1f,
                         Color{255, 200, 80, 255}, 12);
    DrawRectangleRoundedLines(Rectangle{100.0f, 430.0f, 280.0f, 140.0f}, 0.1f, BLACK, 2.0f, 12);

    DrawRectangleLines(Rectangle{80.0f, 80.0f, 300.0f, 180.0f}, BLACK, 2.0f);
    DrawCircleLines(vec2{900.0f, 360.0f}, 150.0f, WHITE, 1.0f);
    DrawLine(vec2{80.0f, 650.0f}, vec2{1200.0f, 650.0f}, WHITE, 1.0f);
    DrawLine(vec2{80.0f, 670.0f}, vec2{1200.0f, 670.0f}, WHITE, 3.0f);

    EndShapes();

    PollEvents();
    SwapBuffers();
  }

  window.reset();
  Terminate();
  return 0;
}
