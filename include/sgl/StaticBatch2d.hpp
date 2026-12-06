#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · StaticBatch2d
//
// Baut wiederholt nutzbare 2D-Geometrie einmal auf der CPU auf und rendert sie
// pro Frame als Batch2d. Die Build-Aufrufe sind CPU-Kommandos; erst build()
// erzeugt Vertex-/Indexdaten. Aendert sich die statische Szene nicht, bleibt der
// Batch unveraendert.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstddef>
#include <memory>
#include <span>
#include <vector>

#include "sgl/Geometry.hpp"
#include "sgl/LineStyle.hpp"
#include "sgl/Render2d.hpp"
#include "sgl/Types.hpp"

namespace sgl {

class Texture2d;

class StaticBatch2d {
public:
    StaticBatch2d() = default;

    StaticBatch2d(const StaticBatch2d&) = delete;
    StaticBatch2d& operator=(const StaticBatch2d&) = delete;
    StaticBatch2d(StaticBatch2d&&) noexcept = default;
    StaticBatch2d& operator=(StaticBatch2d&&) noexcept = default;

    void clear();

    void addRectangle(Rectangle rectangle, Color color);
    void addRectangle(f32 x, f32 y, f32 width, f32 height, Color color);
    void addRectangleLines(Rectangle rectangle, Color color, f32 thickness = 1.0f);
    void addRectangleLines(Rectangle rectangle, Color color, const LineStyle& style);
    void addRectangleRounded(Rectangle rectangle, f32 roundness, Color color, i32 segments = 8);
    void addRectangleRoundedLines(Rectangle rectangle, f32 roundness, Color color,
                                  f32 thickness = 1.0f, i32 segments = 8);
    void addRectangleRoundedLines(Rectangle rectangle, f32 roundness, Color color,
                                  const LineStyle& style, i32 segments = 8);
    void addCircle(vec2 center, f32 radius, Color color);
    void addCircleLines(vec2 center, f32 radius, Color color, f32 thickness = 1.0f);
    void addCircleLines(vec2 center, f32 radius, Color color, const LineStyle& style);
    void addEllipse(vec2 center, f32 radiusX, f32 radiusY, Color color);
    void addEllipseLines(vec2 center, f32 radiusX, f32 radiusY, Color color,
                         f32 thickness = 1.0f);
    void addEllipseLines(vec2 center, f32 radiusX, f32 radiusY, Color color,
                         const LineStyle& style);
    void addTriangle(vec2 a, vec2 b, vec2 c, Color color);
    void addPolygon(std::span<const vec2> points, Color color);
    void addLine(vec2 from, vec2 to, Color color, f32 thickness = 1.0f);
    void addLine(vec2 from, vec2 to, Color color, const LineStyle& style);
    void addPolyline(std::span<const vec2> points, Color color, f32 thickness = 1.0f);
    void addPolyline(std::span<const vec2> points, Color color, const LineStyle& style);
    // Geschlossener Linienzug: der letzte Punkt wird mit dem ersten verbunden.
    void addPolygonOutline(std::span<const vec2> points, Color color, f32 thickness = 1.0f);
    void addPolygonOutline(std::span<const vec2> points, Color color, const LineStyle& style);

    // Kubische Bezier-Kette: 1 + 3n Punkte (Start, K1, K2, Ende, ...).
    void addBezierSpline(std::span<const vec2> points, Color color, f32 thickness = 1.0f,
                         i32 segmentsPerCurve = 32);
    void addBezierSpline(std::span<const vec2> points, Color color, const LineStyle& style,
                         i32 segmentsPerCurve = 32);
    // Catmull-Rom-Spline: alle Punkte liegen auf der Kurve.
    void addCatmullRomSpline(std::span<const vec2> points, Color color,
                             f32 thickness = 1.0f, i32 segmentsPerCurve = 32);
    void addCatmullRomSpline(std::span<const vec2> points, Color color,
                             const LineStyle& style, i32 segmentsPerCurve = 32);

    // Einzelne texturierte Kachel. destination ist das Ziel in der 2D-Ebene,
    // source die Quelle in der Textur.
    void addTile(const Texture2d& texture, Rectangle destination, Rectangle source,
                 Color tint = WHITE);

    // Statischer Kachelplan: ein Raster aus gleich grossen Kacheln. tiles ist
    // row-major (columns * rows Eintraege); ein Eintrag mit leerer Quelle
    // (width oder height null) wird uebersprungen. Die Textur muss bis zum
    // Rendern des Batches am Leben bleiben.
    struct Tile {
        Rectangle source{};
        Color     tint{WHITE};
    };

    void addTilemap(const Texture2d& texture, vec2 origin, vec2 tileSize, i32 columns, i32 rows,
                    std::span<const Tile> tiles);

    // Farb-Raster aus CPU-Pixeln (row-major). Identische Farben einer Zeile
    // werden zu einem Rechteck zusammengefasst, transparente Pixel entfallen.
    // cellSize ist die Kantenlaenge einer Zelle in 2D-Einheiten.
    void addRaster(std::span<const Color> pixels, i32 width, i32 height, vec2 origin,
                   f32 cellSize = 1.0f);

    // Ein gebackenes CPU-Mesh (z. B. BuildTilemapMesh) als texturierte
    // 2D-Geometrie. Mesh und Textur muessen den Batch ueberleben. Damit nutzen
    // 2D- und 3D-Pfad dieselbe Mesh-Beschreibung.
    void addMesh(const Mesh& mesh, const Texture2d& texture, Color tint = WHITE,
                 const mat3& transform = mat3(1.0f));

    void build();

    [[nodiscard]] Batch2d&       batch() noexcept { return m_batch; }
    [[nodiscard]] const Batch2d& batch() const noexcept { return m_batch; }
    [[nodiscard]] bool isDirty() const noexcept { return m_dirty; }
    [[nodiscard]] std::size_t commandCount() const noexcept { return m_commands.size(); }
    [[nodiscard]] std::size_t vertexCount() const noexcept { return m_batch.getVertexCount(); }
    [[nodiscard]] std::size_t indexCount() const noexcept { return m_batch.getIndexCount(); }

private:
    struct Command {
        enum class Type : u8 {
            Rectangle,
            RectangleLines,
            RectangleRounded,
            RectangleRoundedLines,
            Circle,
            CircleLines,
            Ellipse,
            EllipseLines,
            Triangle,
            Polygon,
            Line,
            Polyline,
            PolygonOutline,
            BezierSpline,
            CatmullRomSpline,
            Tile,
            Tilemap,
            Raster,
            Mesh,
        };

        Type            type{Type::Rectangle};
        Rectangle       rectangle{};
        Rectangle       source{};
        vec2            center{};
        f32             radiusX{0.0f};
        f32             radiusY{0.0f};
        vec2            a{};
        vec2            b{};
        vec2            c{};
        Color           color{};
        LineStyle       style;
        f32             roundness{0.0f};
        i32             segments{32};
        const Texture2d* texture{nullptr};
        const Mesh*     mesh{nullptr};
        std::shared_ptr<Mesh> meshStorage;
        mat3            transform{1.0f};
        std::vector<vec2>  points;
    };

    void replay();

    std::vector<Command> m_commands;
    Batch2d              m_batch;
    bool                 m_dirty{true};
};

}  // namespace sgl
