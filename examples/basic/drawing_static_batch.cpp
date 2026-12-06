#include "sgl/sgl.hpp"

#include <array>
#include <span>
#include <glm/gtx/matrix_transform_2d.hpp>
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

  // Fuenfzackiger Stern: 10 Punkte, abwechselnd Aussen- und Innenradius.
  const std::array<vec2, 10> star = {{
    {980.0f, 525.0f}, {1001.2f, 580.9f}, {1060.8f, 583.7f}, {1014.2f, 621.1f},
    {1030.0f, 678.8f}, {980.0f, 646.0f}, {930.0f, 678.8f}, {945.8f, 621.1f},
    {899.2f, 583.7f}, {958.8f, 580.9f},
}};

  // Dieselben Formen wie in drawing.cpp, aber einmalig in einen statischen
  // Batch gebacken. Nur build() erzeugt die Vertex-/Indexdaten.
  StaticBatch2d staticBatch2d;

  staticBatch2d.addRectangle(10, 10, 40, 100, GRAY);
  staticBatch2d.addRectangleLines({60, 10, 40, 100}, YELLOW);

  staticBatch2d.addCircle({180, 60}, 50, BLUE);
  staticBatch2d.addCircleLines({180, 60}, 55, BLACK);

  staticBatch2d.addRectangleRounded({260, 10, 140, 40}, .5f, MAGENTA);
  staticBatch2d.addRectangleRoundedLines({260, 70, 140, 40}, .5f, BLACK);

  staticBatch2d.addEllipse({500, 60}, 40, 60, GREEN);
  staticBatch2d.addEllipseLines({500, 60}, 43, 63, GOLD);

  staticBatch2d.addPolygon(star, CYAN);
  staticBatch2d.addPolygonOutline(star, BLACK);

  staticBatch2d.addCatmullRomSpline(spline, RED, 5.0f);

  staticBatch2d.addBezierSpline(bezier, GREEN, 3.0f);
  // Kontrollpunkte als schwarze Kreise.
  for (const vec2& point : spline) {
    staticBatch2d.addCircle(point, 5.0f, BLACK);
  }
  for (const vec2& point : bezier) {
    staticBatch2d.addCircle(point, 5.0f, BLACK);
  }

  staticBatch2d.build();

  while (!WindowShouldClose()) {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    PollEvents();

    auto renderSize= vec2(GetRenderSize());
    auto transform = mat3{1};
    transform = glm::translate(transform, renderSize/2.0f);
    transform = glm::rotate(transform, static_cast<f32>(GetTime()/16));
    transform = glm::translate(transform, -renderSize/2.0f);

    BeginRender2d(&staticBatch2d.batch(), transform);
    EndRender2d();

    SwapBuffers();
  }

  CloseWindow();
  Terminate();
}
