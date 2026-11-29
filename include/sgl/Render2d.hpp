#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Render2d
//
// Getrennte Sammlung und Rendering von 2D-Primitiven.
//
//   Batch2d batch;
//   Render2d renderer(&batch);
//
//   BeginBatch2d(&batch);
//   DrawRectangle(...);
//   DrawCircle(...);
//   EndBatch2d();
//
//   renderer.begin();
//   renderer.end();
//
// Ein Batch sammelt nur CPU-Geometrie. Gerendert wird erst mit
// Render2d::begin()/end() bzw. BeginRender2d()/EndRender2d(). Die Tiefe wird
// automatisch aus der Reihenfolge der Draw-Aufrufe bestimmt: erster Shape
// hinten, letzter vorne. Alle Shapes werden mit glMultiDrawElements
// gezeichnet.
//
// Batch2d ist opak; die internen Vertex-/Command-Puffer sind privat.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

#include "Color.hpp"
#include "Geometry.hpp"
#include "MeshFont.hpp"
#include "Types.hpp"

namespace sgl {

class Font;

namespace detail {
struct Batch2dAccess;
}

class Batch2d {
public:
    Batch2d() = default;
    ~Batch2d() = default;

    Batch2d(const Batch2d&) = delete;
    Batch2d& operator=(const Batch2d&) = delete;
    Batch2d(Batch2d&&) noexcept = default;
    Batch2d& operator=(Batch2d&&) noexcept = default;

    void clear();

    [[nodiscard]] bool isEmpty() const noexcept { return m_commands.empty(); }
    [[nodiscard]] bool isCollecting() const noexcept { return m_collecting; }
    [[nodiscard]] std::size_t getVertexCount() const noexcept { return m_vertices.size(); }
    [[nodiscard]] std::size_t getIndexCount() const noexcept { return m_indices.size(); }
    [[nodiscard]] std::size_t getCommandCount() const noexcept { return m_commands.size(); }

private:
    friend struct detail::Batch2dAccess;

    struct Vertex {
        vec2 position;
        vec2 local;
        vec2 uv;
        f32  depth;
        vec4 color;
        f32  mode;
    };

    struct Command {
        u32         firstVertex;
        u32         vertexCount;
        u32         firstIndex;
        u32         indexCount;
        bool        lines;
        const Font* texture;
    };

    std::vector<Vertex>  m_vertices;
    std::vector<u32>     m_indices;
    std::vector<Command> m_commands;
    bool                 m_collecting{false};
};

class Render2d {
public:
    explicit Render2d(Batch2d* batch = nullptr);

    Render2d(const Render2d&) = delete;
    Render2d& operator=(const Render2d&) = delete;
    Render2d(Render2d&&) = delete;
    Render2d& operator=(Render2d&&) = delete;

    void begin(Batch2d* batch = nullptr);
    void end();

    [[nodiscard]] Batch2d* getBatch() const noexcept { return m_batch; }
    [[nodiscard]] bool isActive() const noexcept { return m_active; }

private:
    Batch2d* m_batch{nullptr};
    bool     m_active{false};
};

[[nodiscard]] Batch2d&  GetDefaultBatch2d();
[[nodiscard]] Render2d& GetDefaultRender2d();

// ── Sammlung ────────────────────────────────────────────────────────────────
void BeginBatch2d(Batch2d* batch = nullptr); // nullptr = Default-Batch
void EndBatch2d();

// ── Rendering ───────────────────────────────────────────────────────────────
void BeginRender2d(Batch2d* batch = nullptr); // nullptr = Default-Batch
void EndRender2d();

// ── Zeichnen ────────────────────────────────────────────────────────────────
void DrawRectangle(Rectangle rectangle, Color color);
void DrawRectangle(f32 x, f32 y, f32 width, f32 height, Color color);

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

// Klassische kubische Bezier-Kette: 1 + 3n Punkte
// [Start, K1, K2, Ende, K1, K2, Ende, ...]. Die Kontrollpunkte liegen
// ausserhalb der Kurve.
void DrawBezierSpline(std::span<const vec2> points, Color color, f32 thickness = 1.0f,
                      i32 segmentsPerCurve = 32);

// Catmull-Rom-Spline: alle Punkte liegen auf der Kurve. Die virtuellen
// Bezier-Kontrollpunkte werden intern berechnet.
void DrawCatmullRomSpline(std::span<const vec2> points, Color color, f32 thickness = 1.0f,
                          i32 segmentsPerCurve = 32);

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

// ── Text ────────────────────────────────────────────────────────────────────
//
// position ist die linke obere Ecke des Textblocks. Der Default-Font2d wird
// beim ersten Window::Create aus den eingebetteten TTF-Daten geladen.

void SetDefaultFont2d(Font2d font);
[[nodiscard]] const Font2d* GetDefaultFont2d();

void DrawText(std::string_view text, vec2 position, f32 pixelSize, Color color);

void DrawText(std::string_view text, vec2 position, f32 pixelSize, Color color,
              MeshQuality quality);

void DrawText(const Font2d& font, std::string_view text, vec2 position, f32 pixelSize,
              Color color, MeshQuality quality = MeshQuality::High);

void DrawText(const Font& font, std::string_view text, vec2 position, f32 pixelSize,
              Color color);

}  // namespace sgl
