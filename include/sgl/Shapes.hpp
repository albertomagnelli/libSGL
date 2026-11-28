#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Shapes
//
// Gebatchte 2D-Primitive mit Depth-Test. Koordinaten sind Pixel mit Ursprung
// links oben (y nach unten), passend zu Rectangle und Sprite.
//
//   BeginShapes();
//   DrawRectangle(Rectangle{40, 40, 200, 120}, RED);
//   DrawCircle(vec2{320, 200}, 48.0f, BLUE);
//   DrawTriangle(a, b, c, YELLOW);
//   EndShapes();
//
// Die Tiefe wird automatisch aus der Reihenfolge der Draw-Aufrufe bestimmt:
// der erste Shape liegt hinten, der letzte vorne. Alle Shapes eines Batches
// werden mit einem gemeinsamen Vertex-/Indexpuffer und
// glMultiDrawElements gezeichnet.
//
// Wird Draw* ohne BeginShapes/EndShapes aufgerufen, wird sofort ein
// Einzel-Batch geflusht.
// ─────────────────────────────────────────────────────────────────────────────

#include <span>

#include "Color.hpp"
#include "Geometry.hpp"
#include "Types.hpp"

namespace sgl {

void BeginShapes();
void EndShapes();

void DrawRectangle(Rectangle rectangle, Color color);
void DrawRectangle(f32 x, f32 y, f32 width, f32 height, Color color);

// roundness: 0 = eckig, 1 = vollstaendig rund (Radius = halbe kurze Seite).
// segments: Segmente pro Ecke (Standard 8).
void DrawRectangleRounded(Rectangle rectangle, f32 roundness, Color color, i32 segments = 8);
void DrawRectangleRoundedLines(Rectangle rectangle, f32 roundness, Color color,
                               f32 thickness = 1.0f, i32 segments = 8);

void DrawCircle(vec2 center, f32 radius, Color color);
void DrawCircle(f32 centerX, f32 centerY, f32 radius, Color color);

void DrawEllipse(vec2 center, f32 radiusX, f32 radiusY, Color color);
void DrawEllipse(vec2 center, f32 radiusX, f32 radiusY, f32 rotationDegrees, Color color);

void DrawTriangle(vec2 a, vec2 b, vec2 c, Color color);

void DrawPolygon(std::span<const vec2> points, Color color);
void DrawPolygon(std::span<const vec2> outline, std::span<const std::span<const vec2>> holes,
                 Color color);

void DrawLine(vec2 from, vec2 to, Color color, f32 thickness = 1.0f);
void DrawPolyline(std::span<const vec2> points, Color color, f32 thickness = 1.0f);

void DrawRectangleLines(Rectangle rectangle, Color color, f32 thickness = 1.0f);
void DrawCircleLines(vec2 center, f32 radius, Color color, f32 thickness = 1.0f);
void DrawEllipseLines(vec2 center, f32 radiusX, f32 radiusY, Color color, f32 thickness = 1.0f);
void DrawEllipseLines(vec2 center, f32 radiusX, f32 radiusY, f32 rotationDegrees, Color color,
                      f32 thickness = 1.0f);
void DrawTriangleLines(vec2 a, vec2 b, vec2 c, Color color, f32 thickness = 1.0f);
void DrawPolygonLines(std::span<const vec2> points, Color color, f32 thickness = 1.0f);
void DrawPolygonLines(std::span<const vec2> outline,
                      std::span<const std::span<const vec2>> holes, Color color,
                      f32 thickness = 1.0f);

}  // namespace sgl
