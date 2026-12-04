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
// Mehrere Batches koennen nacheinander in denselben Frame gerendert werden:
// jeder Batch loescht standardmaessig nur den Tiefenpuffer (Farbe bleibt) und
// liegt damit ueber dem vorherigen Batch. clearDepth = false erhaelt die
// vorhandene Tiefe.
//
// Batch2d ist opak; die internen Vertex-/Command-Puffer sind privat.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

#include "Color.hpp"
#include "Font.hpp"
#include "Geometry.hpp"
#include "LineStyle.hpp"
#include "Types.hpp"

namespace sgl {

class Font;
class Mesh;
class Sprite;
class Texture2d;

namespace detail {
struct Batch2dAccess;
}

// Zeichenpfad eines 2D-Kommandos. Der Renderer gruppiert Draw-Calls nach diesen
// Arten (zusaetzlich nach Textur/Font/Primitive) und zaehlt sie in den Stats.
enum class Render2dCommandKind : u8 {
    Shape,    // untexturierte Dreiecke (Rechteck, Kreis, Polygon, ...)
    Line,     // Linien/Polyline/Spline (GL_LINES)
    Textured, // texturierte Quads (Sprites, Kacheln)
    Text,     // Bitmap-/SDF-/MSDF-Glyphen
};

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

    // Zaehlt Aenderungen an Geometrie und Kommandos. Gleiche Revision und gleiche
    // Groesse bedeuten fuer den Renderer: die GPU-Geometrie darf unveraendert bleiben.
    [[nodiscard]] u64 getRevision() const noexcept { return m_revision; }
    [[nodiscard]] std::size_t getVertexCount() const noexcept { return m_vertices.size(); }
    [[nodiscard]] std::size_t getIndexCount() const noexcept { return m_indices.size(); }
    [[nodiscard]] std::size_t getCommandCount() const noexcept { return m_commands.size(); }

    // Zeichenpfad eines Kommandos; ungueltige Indizes liefern Shape.
    [[nodiscard]] Render2dCommandKind getCommandKind(std::size_t command) const noexcept;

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
        u32              firstVertex;
        u32              vertexCount;
        u32              firstIndex;
        u32              indexCount;
        bool             lines;
        const Font*      font;
        const Texture2d* texture;
        Render2dCommandKind kind;
    };

    std::vector<Vertex>  m_vertices;
    std::vector<u32>     m_indices;
    std::vector<Command> m_commands;
    bool                 m_collecting{false};

    // Zaehlt jede Aenderung an Geometrie oder Kommandos. Der Renderer benutzt ihn,
    // um gecachte GPU-Geometrie eines Batches zu verwerfen.
    u64 m_revision{0};
};

struct Render2dStats {
    u32 drawCalls{0};
    u32 batches{0};
    u32 commands{0};
    u32 textureSwitches{0};
    u32 stateChanges{0};
    u64 vertices{0};
    u64 indices{0};
    u64 triangles{0};
    u64 geometryUploads{0};
    u64 geometryCacheHits{0};
    f32 gpuTimeMs{0.0f};

    // Aufteilung nach Zeichenpfaden: Kommandos und tatsaechliche Draw-Batches.
    u32 shapeCommands{0};
    u32 lineCommands{0};
    u32 texturedCommands{0};
    u32 textCommands{0};
    u32 shapeBatches{0};
    u32 lineBatches{0};
    u32 texturedBatches{0};
    u32 textBatches{0};
};

class Render2d {
public:
    explicit Render2d(Batch2d* batch = nullptr);

    Render2d(const Render2d&) = delete;
    Render2d& operator=(const Render2d&) = delete;
    Render2d(Render2d&&) = delete;
    Render2d& operator=(Render2d&&) = delete;

    void begin(Batch2d* batch = nullptr, const mat3& transform = mat3(1.0f),
               bool clearDepth = true);
    void begin(const mat3& transform);
    void end();

    [[nodiscard]] Batch2d* getBatch() const noexcept {
        return m_activeBatch != nullptr ? m_activeBatch : m_batch;
    }
    [[nodiscard]] bool isActive() const noexcept { return m_active; }
    [[nodiscard]] const Render2dStats& getStats() const noexcept { return m_stats; }

private:
    Batch2d*      m_batch{nullptr};
    Batch2d*      m_activeBatch{nullptr};
    mat3          m_transform{1.0f};
    bool          m_clearDepth{true};
    bool          m_active{false};
    Render2dStats m_stats{};
};

[[nodiscard]] Batch2d&  GetDefaultBatch2d();
[[nodiscard]] Render2d& GetDefaultRender2d();
[[nodiscard]] const Render2dStats& GetLastRender2dStats();

// Kompakte Diagnosezeile: Draw-Calls, Kommandos, Texturwechsel, Geometrie-Uploads
// und Cache-Treffer.
[[nodiscard]] std::string FormatRender2dStats(const Render2dStats& stats);

// ── Sammlung ────────────────────────────────────────────────────────────────
void BeginBatch2d(Batch2d* batch = nullptr); // nullptr = Default-Batch
void AppendBatch2d(Batch2d* batch = nullptr); // weiterfuellen ohne vorher zu loeschen
void EndBatch2d();

// ── Rendering ───────────────────────────────────────────────────────────────
// transform ist eine homogene 2D-Matrix (verschieben, rotieren, skalieren),
// Standard ist die Einheitsmatrix.
void BeginRender2d(Batch2d* batch = nullptr, const mat3& transform = mat3(1.0f),
                   bool clearDepth = true);
void BeginRender2d(const mat3& transform);
void EndRender2d();

// ── 2D-Transformation ───────────────────────────────────────────────────────
// Spaltenvektoren: uTransform * vec3(position, 1.0). Verkettung z. B. mit
// Translation2d(...) * Rotation2d(...) * Scaling2d(...).
[[nodiscard]] mat3 Translation2d(vec2 offset);
[[nodiscard]] mat3 Rotation2d(f32 degrees); // positiv gegen den Uhrzeigersinn
[[nodiscard]] mat3 Scaling2d(vec2 scale);

// ── Zeichnen ────────────────────────────────────────────────────────────────
void DrawRectangle(Rectangle rectangle, Color color);
void DrawRectangle(f32 x, f32 y, f32 width, f32 height, Color color);

void DrawRectangleRounded(Rectangle rectangle, f32 roundness, Color color, i32 segments = 8);
void DrawRectangleRoundedLines(Rectangle rectangle, f32 roundness, Color color,
                               f32 thickness = 1.0f, i32 segments = 8);
void DrawRectangleRoundedLines(Rectangle rectangle, f32 roundness, Color color,
                               const LineStyle& style, i32 segments = 8);

void DrawCircle(vec2 center, f32 radius, Color color);
void DrawCircle(f32 centerX, f32 centerY, f32 radius, Color color);

void DrawEllipse(vec2 center, f32 radiusX, f32 radiusY, Color color);
void DrawEllipse(vec2 center, f32 radiusX, f32 radiusY, f32 rotationDegrees, Color color);

void DrawTriangle(vec2 a, vec2 b, vec2 c, Color color);

void DrawPolygon(std::span<const vec2> points, Color color);
void DrawPolygon(std::span<const vec2> outline, std::span<const std::span<const vec2>> holes,
                 Color color);

// Linien mit Breite <= 1 zeichnet der Renderer als GL_LINES. Ab Breite > 1
// werden die Segmente als Maschen expandiert; erst dann wirken Cap, Join und
// Strichmuster aus LineStyle.
void DrawLine(vec2 from, vec2 to, Color color, f32 thickness = 1.0f);
void DrawLine(vec2 from, vec2 to, Color color, const LineStyle& style);

void DrawPolyline(std::span<const vec2> points, Color color, f32 thickness = 1.0f);
void DrawPolyline(std::span<const vec2> points, Color color, const LineStyle& style);

// Klassische kubische Bezier-Kette: 1 + 3n Punkte
// [Start, K1, K2, Ende, K1, K2, Ende, ...]. Die Kontrollpunkte liegen
// ausserhalb der Kurve.
void DrawBezierSpline(std::span<const vec2> points, Color color, f32 thickness = 1.0f,
                      i32 segmentsPerCurve = 32);
void DrawBezierSpline(std::span<const vec2> points, Color color, const LineStyle& style,
                      i32 segmentsPerCurve = 32);

// Catmull-Rom-Spline: alle Punkte liegen auf der Kurve. Die virtuellen
// Bezier-Kontrollpunkte werden intern berechnet.
void DrawCatmullRomSpline(std::span<const vec2> points, Color color, f32 thickness = 1.0f,
                          i32 segmentsPerCurve = 32);
void DrawCatmullRomSpline(std::span<const vec2> points, Color color, const LineStyle& style,
                          i32 segmentsPerCurve = 32);

void DrawRectangleLines(Rectangle rectangle, Color color, f32 thickness = 1.0f);
void DrawRectangleLines(Rectangle rectangle, Color color, const LineStyle& style);
void DrawCircleLines(vec2 center, f32 radius, Color color, f32 thickness = 1.0f);
void DrawCircleLines(vec2 center, f32 radius, Color color, const LineStyle& style);
void DrawEllipseLines(vec2 center, f32 radiusX, f32 radiusY, Color color, f32 thickness = 1.0f);
void DrawEllipseLines(vec2 center, f32 radiusX, f32 radiusY, Color color, const LineStyle& style);
void DrawEllipseLines(vec2 center, f32 radiusX, f32 radiusY, f32 rotationDegrees, Color color,
                      f32 thickness = 1.0f);
void DrawEllipseLines(vec2 center, f32 radiusX, f32 radiusY, f32 rotationDegrees, Color color,
                      const LineStyle& style);
void DrawTriangleLines(vec2 a, vec2 b, vec2 c, Color color, f32 thickness = 1.0f);
void DrawTriangleLines(vec2 a, vec2 b, vec2 c, Color color, const LineStyle& style);
void DrawPolygonLines(std::span<const vec2> points, Color color, f32 thickness = 1.0f);
void DrawPolygonLines(std::span<const vec2> points, Color color, const LineStyle& style);
void DrawPolygonLines(std::span<const vec2> outline,
                      std::span<const std::span<const vec2>> holes, Color color,
                      f32 thickness = 1.0f);
void DrawPolygonLines(std::span<const vec2> outline, std::span<const std::span<const vec2>> holes,
                      Color color, const LineStyle& style);

// ── Texturen und Sprites ────────────────────────────────────────────────────
//
// DrawTexture: destination.x/y ist die linke obere Ecke vor der Rotation.
// DrawSprite: position ist der Bezugspunkt (Sprite::getOrigin()); Quelle, Tint
// und Flip kommen aus dem Sprite. origin ist normiert (0..1) und der Punkt, um
// den gedreht wird. rotationDegrees ist in Grad, positiv gegen den
// Uhrzeigersinn (bei y nach unten). Textur und Sprite muessen bis zum
// EndRender2d() des Batches am Leben bleiben.

void DrawTexture(const Texture2d& texture, vec2 position, Color tint = WHITE);

void DrawTexture(const Texture2d& texture, Rectangle source, vec2 position,
                 Color tint = WHITE);

void DrawTexture(const Texture2d& texture, Rectangle source, Rectangle destination,
                 vec2 origin, f32 rotationDegrees, Color tint = WHITE);

// Quelle, Ursprung, Tint und Flip kommen aus dem Sprite.
void DrawSprite(const Sprite& sprite, vec2 position, f32 rotationDegrees = 0.0f);

// CPU-Mesh als 2D-Geometrie sammeln. Die texturierte Fassung bindet die Textur
// und nutzt die Mesh-UVs; die untexturierte Fassung zeichnet die Vertex-Farben
// (z. B. fuer BuildRasterMesh). Mesh und Textur muessen bis EndRender2d() leben.
void DrawMesh2d(const Mesh& mesh, const Texture2d& texture, const mat3& transform = mat3(1.0f),
                Color tint = WHITE);
void DrawMesh2d(const Mesh& mesh, const mat3& transform = mat3(1.0f), Color tint = WHITE);

// ── Text ────────────────────────────────────────────────────────────────────
//
// position ist die linke obere Ecke des Textblocks. Der Default-Font ist ein
// gehinteter Bitmap-Atlas (12 px) aus der eingebetteten TTF und wird beim
// ersten Window::Create geladen.

// Opt-in: rundet Glyph-Ursprünge auf ganze Pixel. Sinnvoll fuer kleine
// Bitmap-Schriften; SDF/MSDF bleiben standardmaessig subpixelgenau.
void SetTextPixelSnap(bool enabled);
[[nodiscard]] bool IsTextPixelSnap();

void DrawText(std::string_view text, vec2 position, f32 pixelSize, Color color);

void DrawText(const Font& font, std::string_view text, vec2 position, f32 pixelSize,
              Color color);

}  // namespace sgl
