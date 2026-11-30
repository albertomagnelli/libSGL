//
// Created by ingsto on 28.11.26.
//
#include <sgl/sgl.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>

using namespace sgl;
using namespace gl;

auto main() -> i32 {
  // Default: 4x-MSAA, damit Mesh-Glyphen und Formen kantengeglaettet sind.
  auto created = CreateWindow(1280, 720, "2d Scratch");
  if (!created) {
    std::fprintf(stderr, "Fenster: %d %s\n", static_cast<int>(created.error().code),
                 created.error().message.c_str());
    return 1;
  }
  std::unique_ptr<Window> window = std::move(*created);

  glClearColor(0.4f, 0.6f, 0.8f, 1.0f);

  Batch2d  batch;

  const std::array<vec2, 6> concave = {{
      {420.0f, 120.0f}, {620.0f, 120.0f}, {620.0f, 220.0f},
      {520.0f, 220.0f}, {520.0f, 320.0f}, {420.0f, 320.0f},
  }};

  // Eigene Font2d aus einer Systemschrift; muss bis zum Rendern des Batches
  // am Leben bleiben.
  Font2d customFont;
  if (const std::filesystem::path path = FindSystemFont(); !path.empty()) {
    customFont = Font2d::FromFile(path);
  }

  // Prozedurale Textur fuer DrawTexture/DrawSprite. Textur und Sprite muessen
  // bis zum Rendern des Batches am Leben bleiben.

  Image spriteImage(96, 96, ImageFormat::Rgba);
  for (i32 y = 0; y < 96; ++y) {
    for (i32 x = 0; x < 96; ++x) {
      const bool even = (((x / 12) + (y / 12)) % 2) == 0;
      spriteImage.setChannel(x, y, 0, even ? 255 : 60);
      spriteImage.setChannel(x, y, 1, 170);
      spriteImage.setChannel(x, y, 2, even ? 60 : 255);
      spriteImage.setChannel(x, y, 3, 255);
    }
  }

  TextureOptions spriteOptions;
  spriteOptions.minFilter = TextureFilter::Nearest;
  spriteOptions.magFilter = TextureFilter::Nearest;
  spriteOptions.mipmaps   = MipmapMode::None;
  const Texture2d spriteTexture = Texture2d::FromImage(spriteImage, spriteOptions);

  Sprite sprite;
  sprite.loadFromImage(spriteImage);
  sprite.setTint(Color{255, 200, 220, 255});

  // Sammlung: die Tiefe kommt aus der Reihenfolge (spaeter = vorne).
  BeginBatch2d(&batch);

  DrawRectangle(Rectangle{120.0f, 120.0f, 360.0f, 220.0f}, RED);
  DrawRectangle(Rectangle{260.0f, 220.0f, 360.0f, 220.0f}, GREEN);

  DrawCircle(vec2{900.0f, 360.0f}, 140.0f, BLUE);
  DrawCircle(vec2{820.0f, 300.0f}, 60.0f, YELLOW);

  DrawEllipse(vec2{400.0f, 520.0f}, 160.0f, 80.0f, ORANGE);
  DrawTriangle(vec2{600.0f, 120.0f}, vec2{760.0f, 300.0f}, vec2{440.0f, 300.0f}, MAGENTA);
  DrawPolygon(std::span<const vec2>(concave), Color{180, 120, 255, 255});

  DrawRectangleRounded(Rectangle{100.0f, 430.0f, 280.0f, 140.0f}, 0.4f,
                       Color{255, 200, 80, 255}, 12);
  DrawRectangleRoundedLines(Rectangle{100.0f, 430.0f, 280.0f, 140.0f}, 0.4f, BLACK, 2.0f, 12);

  DrawRectangleLines(Rectangle{80.0f, 80.0f, 300.0f, 180.0f}, BLACK, 2.0f);
  DrawCircleLines(vec2{900.0f, 360.0f}, 150.0f, WHITE, 1.0f);
  DrawLine(vec2{80.0f, 650.0f}, vec2{1200.0f, 650.0f}, WHITE, 1.0f);
  DrawLine(vec2{80.0f, 670.0f}, vec2{1200.0f, 670.0f}, WHITE, 3.0f);

  // Klassische Bezier-Kette: [Start, K1, K2, Ende].
  constexpr std::array<vec2, 4> bezier = {{
      {640.0f, 170.0f}, {780.0f, 60.0f}, {1040.0f, 260.0f}, {1200.0f, 150.0f},
  }};
  DrawBezierSpline(std::span<const vec2>(bezier), Color{255, 90, 90, 255}, 3.0f);

  // Catmull-Rom: alle Punkte liegen auf der Kurve.
  const std::array<vec2, 6> catmull = {{
      {700.0f, 700.0f}, {800.0f, 675.0f}, {900.0f, 710.0f},
      {1000.0f, 675.0f}, {1100.0f, 700.0f}, {1180.0f, 690.0f},
  }};
  DrawCatmullRomSpline(std::span<const vec2>(catmull), Color{90, 255, 160, 255}, 3.0f);

  // Textur, gedreht um die Mitte.
  DrawTexture(spriteTexture, Rectangle{0.0f, 0.0f, 96.0f, 96.0f},
              Rectangle{1080.0f, 500.0f, 120.0f, 120.0f}, vec2{0.5f, 0.5f}, 25.0f, WHITE);

  // Sprite mit Tint und Rotation um seinen Ursprung (Standard: Mitte).
  if (sprite.isValid()) {
    DrawSprite(sprite, vec2{700.0f, 520.0f}, -15.0f);
  }

  // Text mit dem Default-Font2d (scharfes Mesh aus den eingebetteten TTF-Daten).
  DrawText("Default-Font2d: scharfes Mesh", vec2{600.0f, 40.0f}, 28.0f, WHITE);

  if (customFont.isValid()) {
    DrawText(customFont, "Font2d aus Systemschrift", vec2{600.0f, 600.0f}, 24.0f, YELLOW);
  }

  EndBatch2d();

  // Interaktive 2D-Transformation: Cursortasten verschieben, +/- skalieren.
  vec2 pan{0.0f, 0.0f};
  f32  viewScale    = 1.0f;
  f64  previousTime = GetTime();

  constexpr vec2 center{640.0f, 360.0f};
  constexpr f32  moveSpeed  = 300.0f;
  constexpr f32  scaleSpeed = 0.8f;

  while (!WindowShouldClose()) {
    const f64 now   = GetTime();
    const f32 delta = static_cast<f32>(std::clamp(now - previousTime, 0.0, 0.1));
    previousTime    = now;

    if (IsKeyDown(Key::Left)) pan.x -= moveSpeed * delta;
    if (IsKeyDown(Key::Right)) pan.x += moveSpeed * delta;
    if (IsKeyDown(Key::Up)) pan.y -= moveSpeed * delta;
    if (IsKeyDown(Key::Down)) pan.y += moveSpeed * delta;

    // Plus/Minus inkl. Ziffernblock und deutschem Tastaturlayout.
    const bool plus = IsKeyDown(Key::Equal) || IsKeyDown(Key::KPAdd) ||
                      IsKeyDown(Key::RightBracket);
    const bool minus = IsKeyDown(Key::Minus) || IsKeyDown(Key::KPSubtract) ||
                       IsKeyDown(Key::Slash);

    if (plus) viewScale *= 1.0f + (scaleSpeed * delta);
    if (minus) viewScale *= 1.0f - (scaleSpeed * delta);
    viewScale = std::clamp(viewScale, 0.2f, 4.0f);

    const f32 angle = std::sin(static_cast<f32>(now) * 0.5f) * 6.0f;
    const mat3 transform =
        Translation2d(pan) *
        Translation2d(center) * Rotation2d(angle) * Scaling2d(vec2{viewScale, viewScale}) *
        Translation2d(-center);

    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (IsKeyDown(Key::Escape)) window->setCloseRequested(true);

    BeginRender2d(&batch, transform);
    EndRender2d();

    PollEvents();
    SwapBuffers();
  }

  window.reset();
  Terminate();
  return 0;
}
