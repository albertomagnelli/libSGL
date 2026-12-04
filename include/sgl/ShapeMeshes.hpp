#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · ShapeMeshes
//
// Statische 2D-Formen als 3D-Mesh: die Builder tessellieren Rechteck, Kreis,
// Ellipse, Polygon, Linien und Splines einmal auf der CPU. Das Ergebnis ist ein
// normales sgl::Mesh in der Ebene z = 0 (Normal +Z) und kann als Asset in den
// Geometrie-Pool geladen und über Instanzen vervielfältigt werden. Dicke Linien
// nutzen dieselbe Tessellation wie die dynamischen 2D-Linien.
// ─────────────────────────────────────────────────────────────────────────────

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Geometry.hpp"
#include "LineStyle.hpp"
#include "Model.hpp"
#include "Types.hpp"

namespace sgl {

// Formtyp einer statischen 2D-Form, die als 3D-Mesh in der Ebene z = 0 gebaut wird.
enum class ShapeKind3d : u8 {
    Rectangle,
    Circle,
    Ellipse,
    Polygon,
    Line,
    Polyline,
    Spline,
    Tilemap,
    Raster,
};

// Kachel einer statischen Kachelebene. `destination` liegt in der Ebene z = 0
// (y waechst nach oben), die UVs sind normalisiert (0..1) und beziehen sich auf
// die Albedo-Textur des Materials. `uvMin.y` ist die Oberkante der Quelle,
// `uvMax.y` die Unterkante - dieselbe Zuordnung wie die der 2D-Pfade.
struct ShapeTile {
    Rectangle destination{};
    vec2      uvMin{0.0f, 0.0f};
    vec2      uvMax{1.0f, 1.0f};
    Color     tint{WHITE};

    bool operator==(const ShapeTile& other) const noexcept {
        return destination == other.destination && uvMin == other.uvMin && uvMax == other.uvMax &&
               tint == other.tint;
    }
};

// Beschreibung einer statischen Form. Sie enthaelt nur CPU-Daten und ist der
// Schluessel fuer den Form-Mesh-Cache: gleiche Beschreibung, gleiches Mesh.
struct ShapeDescription {
    ShapeKind3d kind{ShapeKind3d::Rectangle};

    Rectangle rectangle{};                 // Rectangle
    vec2      center{0.0f, 0.0f};         // Circle, Ellipse
    f32       radius{1.0f};               // Circle
    f32       radiusX{1.0f};              // Ellipse
    f32       radiusY{1.0f};              // Ellipse
    f32       rotationDegrees{0.0f};      // Ellipse
    i32       segments{32};               // Circle, Ellipse, Spline
    bool      catmullRom{false};          // Spline
    bool      closed{false};              // Polyline: letzter Punkt mit erstem verbunden
    bool      stroked{false};             // Spline: Linienzug mit Cap/Join statt Band

    LineStyle style;                      // Line, Polyline, Spline
    std::vector<vec2>           outline;  // Line, Polyline, Spline, Polygon-Umriss
    std::vector<std::vector<vec2>> holes; // Polygon-Löcher
    std::vector<ShapeTile>      tiles;    // Tilemap: eine Kachel ist ein Rechteck mit eigenen UVs

    // Raster: Farb-Pixel row-major. Gleiche Farben einer Zeile werden beim Bauen
    // zu einem Rechteck zusammengefasst; der Mesh traegt die Farben als
    // Vertex-Farben. Dadurch ist der Raster ein persistentes Mesh ohne Textur.
    i32               rasterWidth{0};
    i32               rasterHeight{0};
    vec2              rasterOrigin{0.0f, 0.0f};
    f32               rasterCellSize{1.0f};
    std::vector<Color> pixels;

    bool operator==(const ShapeDescription& other) const noexcept {
        return kind == other.kind &&
               rectangle.x == other.rectangle.x && rectangle.y == other.rectangle.y &&
               rectangle.width == other.rectangle.width && rectangle.height == other.rectangle.height &&
               center.x == other.center.x && center.y == other.center.y &&
               radius == other.radius && radiusX == other.radiusX && radiusY == other.radiusY &&
               rotationDegrees == other.rotationDegrees && segments == other.segments &&
               catmullRom == other.catmullRom && closed == other.closed &&
               stroked == other.stroked && style == other.style &&
               outline == other.outline && holes == other.holes && tiles == other.tiles &&
               rasterWidth == other.rasterWidth && rasterHeight == other.rasterHeight &&
               rasterOrigin == other.rasterOrigin && rasterCellSize == other.rasterCellSize &&
               pixels == other.pixels;
    }
};

// Grundformen. Die UVs liegen im Bereich 0..1 und folgen den Mesh-Grenzen.
[[nodiscard]] Mesh BuildRectangleMesh(Rectangle rectangle, std::string_view name = "rectangle");
[[nodiscard]] Mesh BuildCircleMesh(vec2 center, f32 radius, i32 segments = 32,
                                   std::string_view name = "circle");
[[nodiscard]] Mesh BuildEllipseMesh(vec2 center, f32 radiusX, f32 radiusY,
                                    f32 rotationDegrees = 0.0f, i32 segments = 32,
                                    std::string_view name = "ellipse");

// Polygon mit optionalen Löchern. Die Triangulierung übernimmt earcut.
[[nodiscard]] Mesh BuildPolygonMesh(std::span<const vec2> outline,
                                    std::span<const std::span<const vec2>> holes = {},
                                    std::string_view name = "polygon");

// Spline als Maschenstreifen mit Dicke: Kubische Bézier (points.size() == 1 + 3n)
// oder Catmull-Rom (points.size() >= 2), jeweils auf die Ebene z = 0 gelegt.
// Die UVs folgen der Bogenlaenge entlang des Streifens.
[[nodiscard]] Mesh BuildSplineMesh(std::span<const vec2> points, f32 thickness = 1.0f,
                                   bool catmullRom = false, i32 segmentsPerCurve = 32,
                                   std::string_view name = "spline");

// Linien als Mesh in der Ebene z = 0. Die Tessellation ist dieselbe wie die der
// dynamischen 2D-Linien: Segmente als Streifen, Cap an offenen Enden, Join an
// inneren Punkten, Strichmuster nach Bogenlaenge.
[[nodiscard]] Mesh BuildLineMesh(vec2 from, vec2 to, const LineStyle& style = {},
                                 std::string_view name = "line");

// Polylinie als Mesh, optional geschlossen (dann ohne Caps).
[[nodiscard]] Mesh BuildPolylineMesh(std::span<const vec2> points, const LineStyle& style = {},
                                     bool closed = false, std::string_view name = "polyline");

// Spline als Linienzug mit Cap, Join und Strichmuster: dieselbe Kurve wie
// BuildSplineMesh, aber als expandierte Linie statt als Band mit
// Bogenlaengen-UVs.
[[nodiscard]] Mesh BuildSplineStrokeMesh(std::span<const vec2> points, const LineStyle& style = {},
                                         bool catmullRom = false, i32 segmentsPerCurve = 32,
                                         std::string_view name = "spline stroke");

// Kachelebene als ein Mesh: jede Kachel ist ein Rechteck in der Ebene z = 0 mit
// eigenen UVs in die Albedo-Textur des Materials. Eine Ebene ist damit eine
// persistente Pool-Range und kann ueber Instanzen vervielfaeltigt werden.
// Kacheln ohne Flaeche entfallen.
[[nodiscard]] Mesh BuildTilemapMesh(std::span<const ShapeTile> tiles,
                                    std::string_view name = "tilemap");

// Farb-Raster als ein Mesh mit Vertex-Farben: jede Zeile wird in Laeufe gleicher
// Farbe zusammengefasst, transparente Pixel entfallen. `cellSize` ist die
// Kantenlaenge einer Zelle in 2D-Einheiten. Das Mesh ist persistent und braucht
// keine Textur.
[[nodiscard]] Mesh BuildRasterMesh(std::span<const Color> pixels, i32 width, i32 height,
                                   vec2 origin = vec2(0.0f), f32 cellSize = 1.0f,
                                   std::string_view name = "raster");

// Linienzug als Linienliste: ein Vertex pro Punkt, je zwei Indizes pro Segment.
// Solche Meshes gehoeren zu `RenderContentKind::Line` und werden im 3D-Pfad mit
// GL_LINES gezeichnet - duenne Linien brauchen kein Maschenband minimaler Breite.
// Entartete Segmente (zwei identische Punkte) entfallen.
[[nodiscard]] Mesh BuildLineSegmentsMesh(vec2 from, vec2 to,
                                         std::string_view name = "line segments");

[[nodiscard]] Mesh BuildPolylineSegmentsMesh(std::span<const vec2> points, bool closed = false,
                                             std::string_view name = "polyline segments");

// Hilft beim Uebertragen eines Kachelplans: `sources` ist row-major
// (columns * rows Eintraege), `textureSize` die Groesse der Quelltextur in
// Pixeln. Leere Quellen (width oder height null) ergeben eine Kachel ohne
// Flaeche, die beim Bauen entfaellt.
[[nodiscard]] std::vector<ShapeTile> MakeShapeTiles(vec2 origin, vec2 tileSize, i32 columns,
                                                    i32 rows, std::span<const Rectangle> sources,
                                                    vec2 textureSize);

// Baut die in `description` beschriebene Form. Entartete Angaben ergeben ein
// leeres Mesh.
[[nodiscard]] Mesh BuildShapeMesh3d(const ShapeDescription& description);

}  // namespace sgl
