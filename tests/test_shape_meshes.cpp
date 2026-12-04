#include <catch_amalgamated.hpp>

#include <cmath>
#include <span>
#include <string>
#include <vector>

#include <sgl/ShapeMeshes.hpp>

using namespace sgl;

namespace {

// Summe der Dreiecksflaechen im 2D.
f32 MeshArea(const Mesh& mesh) {
    const auto& vertices = mesh.getVertices();
    const auto& indices  = mesh.getIndices();

    f32 area = 0.0f;
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
        const vec3& a = vertices[indices[i]].getPosition();
        const vec3& b = vertices[indices[i + 1]].getPosition();
        const vec3& c = vertices[indices[i + 2]].getPosition();

        const f32 cross = ((b.x - a.x) * (c.y - a.y)) - ((b.y - a.y) * (c.x - a.x));
        area += std::abs(cross) * 0.5f;
    }
    return area;
}

bool IndicesInBounds(const Mesh& mesh) {
    const std::size_t vertexCount = mesh.getVertices().size();
    for (const u32 index : mesh.getIndices()) {
        if (index >= vertexCount) return false;
    }
    return true;
}

}  // namespace

TEST_CASE("ShapeMeshes baut Rechteck und Kreis als 3D-Mesh", "[shapes][meshbuilder]") {
    const Mesh rectangle = BuildRectangleMesh(Rectangle{10.0f, 20.0f, 40.0f, 30.0f});

    CHECK(rectangle.getVertices().size() == 4u);
    CHECK(rectangle.getIndices().size() == 6u);
    CHECK(rectangle.getName() == "rectangle");
    CHECK(MeshArea(rectangle) == Catch::Approx(1200.0f));
    for (const MeshVertex& vertex : rectangle.getVertices()) {
        CHECK(vertex.getPosition().z == 0.0f);
        CHECK(vertex.getNormal().z == Catch::Approx(1.0f));
    }

    // Entartete Angaben ergeben ein leeres Mesh.
    CHECK(BuildRectangleMesh(Rectangle{10.0f, 20.0f, 0.0f, 30.0f}).getVertices().empty());

    const Mesh circle = BuildCircleMesh(vec2(0.0f, 0.0f), 1.0f, 8);
    CHECK(circle.getVertices().size() == 8u);
    CHECK(circle.getIndices().size() == 18u);
    CHECK(circle.getName() == "circle");

    // Das Achteck naehert die Kreisflaeche: Facher der Umrisskette mit 6 Dreiecken.
    CHECK(MeshArea(circle) == Catch::Approx(2.82842712474619f).margin(0.01f));
    CHECK(BuildCircleMesh(vec2(0.0f, 0.0f), 0.0f).getVertices().empty());
}

TEST_CASE("ShapeMeshes baut Ellipse und Polygon mit Loch", "[shapes][meshbuilder][polygon]") {
    const Mesh ellipse = BuildEllipseMesh(vec2(5.0f, 5.0f), 2.0f, 1.0f, 0.0f, 16);
    CHECK(ellipse.getVertices().size() == 16u);
    CHECK(ellipse.getIndices().size() == 42u);
    CHECK(ellipse.getName() == "ellipse");

    // 16-Eck-Faecher der Ellipse mit Halbachsen 2 und 1.
    CHECK(MeshArea(ellipse) == Catch::Approx(6.1229346f).margin(0.01f));
    CHECK(BuildEllipseMesh(vec2(0.0f, 0.0f), 0.0f, 1.0f).getVertices().empty());

    const std::vector<vec2> outline{
        vec2(0.0f, 0.0f), vec2(4.0f, 0.0f), vec2(4.0f, 4.0f), vec2(0.0f, 4.0f),
    };
    const std::vector<vec2> hole{
        vec2(1.0f, 1.0f), vec2(3.0f, 1.0f), vec2(3.0f, 3.0f), vec2(1.0f, 3.0f),
    };
    const std::vector<std::span<const vec2>> holes{std::span<const vec2>(hole)};

    const Mesh polygon = BuildPolygonMesh(std::span<const vec2>(outline), std::span(holes));
    CHECK(polygon.getVertices().size() == 8u);
    CHECK(IndicesInBounds(polygon));
    CHECK(polygon.getName() == "polygon");

    // Quadrat 16 minus Loch 4.
    CHECK(MeshArea(polygon) == Catch::Approx(12.0f).margin(0.01f));

    const Mesh plain = BuildPolygonMesh(std::span<const vec2>(outline));
    CHECK(plain.getVertices().size() == 4u);
    CHECK(MeshArea(plain) == Catch::Approx(16.0f).margin(0.01f));

    CHECK(BuildPolygonMesh(std::span<const vec2>{}).getVertices().empty());
}

TEST_CASE("ShapeMeshes backet Bezier- und Catmull-Rom-Splines", "[shapes][meshbuilder][spline]") {
    const std::vector<vec2> bezier{
        vec2(0.0f, 0.0f), vec2(10.0f, 20.0f), vec2(30.0f, -10.0f), vec2(40.0f, 10.0f),
    };

    const Mesh spline = BuildSplineMesh(std::span<const vec2>(bezier), 2.0f, false, 8);

    // 9 Stuetzstellen (8 Segmente + Endpunkt), je zwei Vertex pro Streifenseite.
    CHECK(spline.getVertices().size() == 18u);
    CHECK(spline.getIndices().size() == 48u);
    CHECK(spline.getName() == "spline");
    CHECK(IndicesInBounds(spline));
    CHECK(MeshArea(spline) > 0.0f);

    // Bogenlaengen-UVs: u waechst entlang des Streifens.
    const auto& vertices = spline.getVertices();
    CHECK(vertices[0].getUv().x == Catch::Approx(0.0f));
    CHECK(vertices[vertices.size() - 1].getUv().x == Catch::Approx(1.0f).margin(0.01f));

    const std::vector<vec2> catmull{
        vec2(0.0f, 0.0f), vec2(10.0f, 5.0f), vec2(20.0f, 0.0f),
    };
    const Mesh baked = BuildSplineMesh(std::span<const vec2>(catmull), 1.0f, true, 4);

    // 2 Kurven mit 4 Segmenten + Endpunkt = 9 Stuetzstellen.
    CHECK(baked.getVertices().size() == 18u);
    CHECK(baked.getIndices().size() == 48u);
    CHECK(baked.getName() == "spline");

    // Ungueltige Punktzahlen ergeben ein leeres Mesh.
    CHECK(BuildSplineMesh(std::span<const vec2>(bezier.begin(), bezier.begin() + 3)).getVertices().empty());
    CHECK(BuildSplineMesh(std::span<const vec2>(catmull.begin(), catmull.begin() + 1)).getVertices().empty());
}

TEST_CASE("ShapeMeshes baut Linien mit Cap und Join", "[shapes][meshbuilder][lines]") {
    LineStyle style;
    style.width = 4.0f;

    const Mesh butt = BuildLineMesh(vec2(0.0f, 0.0f), vec2(60.0f, 0.0f), style);
    CHECK(butt.getVertices().size() == 4u);
    CHECK(butt.getIndices().size() == 6u);
    CHECK(butt.getName() == "line");
    CHECK(IndicesInBounds(butt));

    // Butt-Cap: ein Rechteck von 60 Laenge und 4 Breite.
    CHECK(MeshArea(butt) == Catch::Approx(240.0f).margin(0.01f));

    style.cap = LineCap::Square;
    const Mesh square = BuildLineMesh(vec2(0.0f, 0.0f), vec2(60.0f, 0.0f), style);
    CHECK(square.getVertices().size() == 4u);
    // Square-Cap: die Masche reicht an beiden Enden um die halbe Breite hinaus.
    CHECK(MeshArea(square) == Catch::Approx(256.0f).margin(0.01f));

    style.cap = LineCap::Round;
    const Mesh round = BuildLineMesh(vec2(0.0f, 0.0f), vec2(60.0f, 0.0f), style);
    CHECK(round.getVertices().size() > butt.getVertices().size());
    // Zwei Halbkreise mit Radius 2: 2 * pi * r^2 = 12,57, als Polygon etwas kleiner.
    CHECK(MeshArea(round) > MeshArea(butt) + 12.0f);
    CHECK(MeshArea(round) < MeshArea(butt) + 12.7f);

    // Entartete Linien ergeben ein leeres Mesh.
    CHECK(BuildLineMesh(vec2(1.0f, 1.0f), vec2(1.0f, 1.0f), style).getVertices().empty());
    CHECK(BuildPolylineMesh(std::span<const vec2>{}).getVertices().empty());
}

TEST_CASE("ShapeMeshes baut Polylinien mit Join und Strichmuster",
          "[shapes][meshbuilder][lines][polygon]") {
    const std::vector<vec2> square{
        vec2(0.0f, 0.0f), vec2(60.0f, 0.0f), vec2(60.0f, 60.0f), vec2(0.0f, 60.0f),
    };

    LineStyle style;
    style.width = 2.0f;
    style.join  = LineJoin::Miter;

    const Mesh closed = BuildPolylineMesh(std::span<const vec2>(square), style, true);
    CHECK(closed.getVertices().size() == 16u);
    CHECK(closed.getIndices().size() == 24u);
    CHECK(closed.getName() == "polyline");
    CHECK(IndicesInBounds(closed));

    // Geschlossener Umriss: 62 x 62 minus 58 x 58.
    CHECK(MeshArea(closed) == Catch::Approx(480.0f).margin(0.01f));

    style.join = LineJoin::Bevel;
    const Mesh bevel = BuildPolylineMesh(std::span<const vec2>(square), style, true);
    CHECK(bevel.getVertices().size() == 28u);
    CHECK(bevel.getIndices().size() == 36u);
    // Ein Bevel fuellt die Luecke an jeder Ecke mit einem eigenen Dreieck: die
    // Summe der Dreiecksflaechen ist groesser als beim Miter.
    CHECK(MeshArea(bevel) > MeshArea(closed));
    CHECK(MeshArea(bevel) < MeshArea(closed) + 20.0f);

    // Offener Zug: drei Segmente, ein innerer Join und zwei Butt-Caps.
    const Mesh open = BuildPolylineMesh(std::span<const vec2>(square), style, false);
    CHECK(open.getVertices().size() == 18u);
    CHECK(MeshArea(open) < MeshArea(closed));

    style.dashed    = true;
    style.dashLength = 20.0f;
    style.gapLength  = 10.0f;

    const Mesh dashed = BuildPolylineMesh(std::span<const vec2>(square), style, true);
    CHECK(dashed.getVertices().size() > 0u);
    CHECK(IndicesInBounds(dashed));
    CHECK(MeshArea(dashed) < MeshArea(bevel));

    const std::vector<vec2> samePoint{vec2(3.0f, 3.0f), vec2(3.0f, 3.0f)};
    CHECK(BuildPolylineMesh(std::span<const vec2>(samePoint), style, true).getVertices().empty());
}

TEST_CASE("ShapeMeshes backt Splines als Band und als Linienzug",
          "[shapes][meshbuilder][lines][spline]") {
    // Drei kollineare Stuetzstellen: Catmull-Rom liefert eine gerade Kurve.
    const std::vector<vec2> straight{
        vec2(0.0f, 0.0f), vec2(10.0f, 0.0f), vec2(20.0f, 0.0f),
    };

    LineStyle style;
    style.width = 2.0f;

    const Mesh stroke = BuildSplineStrokeMesh(std::span<const vec2>(straight), style, true, 4);

    // 2 Kurven mit 4 Segmenten + Endpunkt = 9 Stuetzstellen, 8 Segmente als Streifen.
    CHECK(stroke.getVertices().size() == 32u);
    CHECK(stroke.getIndices().size() == 48u);
    CHECK(stroke.getName() == "spline stroke");
    CHECK(IndicesInBounds(stroke));
    CHECK(MeshArea(stroke) == Catch::Approx(40.0f).margin(0.01f));

    // Dasselbe Band mit Bogenlaengen-UVs statt expandierter Linie.
    const Mesh ribbon = BuildSplineMesh(std::span<const vec2>(straight), 2.0f, true, 4);
    CHECK(ribbon.getVertices().size() == 18u);
    CHECK(ribbon.getIndices().size() == 48u);

    // Die Band-UVs folgen der Bogenlaenge, die Linienzug-UVs der Grenzkontur.
    CHECK(ribbon.getVertices().front().getUv().x == Catch::Approx(0.0f));
    CHECK(stroke.getVertices().front().getUv().x >= 0.0f);
    CHECK(stroke.getVertices().front().getUv().x <= 1.0f);

    const std::vector<vec2> bezier{
        vec2(0.0f, 0.0f), vec2(10.0f, 20.0f), vec2(30.0f, -10.0f), vec2(40.0f, 10.0f),
    };
    const Mesh curved = BuildSplineStrokeMesh(std::span<const vec2>(bezier), style, false, 8);
    CHECK(curved.getVertices().size() >= 32u);
    CHECK(MeshArea(curved) > 0.0f);

    CHECK(BuildSplineStrokeMesh(std::span<const vec2>(bezier.begin(), bezier.begin() + 3), style)
              .getVertices()
              .empty());
}

TEST_CASE("BuildShapeMesh3d baut Linien aus der Beschreibung", "[shapes][meshbuilder][lines]") {
    LineStyle style;
    style.width = 3.0f;
    style.cap   = LineCap::Round;

    ShapeDescription line;
    line.kind   = ShapeKind3d::Line;
    line.outline = {vec2(0.0f, 0.0f), vec2(20.0f, 0.0f)};
    line.style  = style;

    const Mesh lineMesh = BuildShapeMesh3d(line);
    CHECK(lineMesh.getVertices().size() > 4u);
    CHECK(MeshArea(lineMesh) > 60.0f);

    ShapeDescription polyline;
    polyline.kind   = ShapeKind3d::Polyline;
    polyline.outline = {vec2(0.0f, 0.0f), vec2(10.0f, 0.0f), vec2(10.0f, 10.0f)};
    polyline.style  = style;
    polyline.closed = false;

    const Mesh openMesh = BuildShapeMesh3d(polyline);
    CHECK(openMesh.getVertices().size() > 0u);

    polyline.closed = true;
    const Mesh closedMesh = BuildShapeMesh3d(polyline);
    CHECK(closedMesh.getVertices().size() > 0u);
    CHECK(closedMesh.getVertices().size() != openMesh.getVertices().size());

    // Beschreibung ohne Linienpunkte ergibt ein leeres Mesh.
    ShapeDescription emptyLine;
    emptyLine.kind = ShapeKind3d::Line;
    CHECK(BuildShapeMesh3d(emptyLine).getVertices().empty());

    // Spline als Band und als Linienzug: gleiche Kurve, unterschiedliche Masche.
    LineStyle plain;
    plain.width = 3.0f;

    ShapeDescription spline;
    spline.kind     = ShapeKind3d::Spline;
    spline.outline  = {vec2(0.0f, 0.0f), vec2(10.0f, 0.0f), vec2(20.0f, 0.0f)};
    spline.style    = plain;
    spline.segments = 4;
    spline.catmullRom = true;

    const Mesh ribbon = BuildShapeMesh3d(spline);
    CHECK(ribbon.getName() == "spline");
    CHECK(ribbon.getVertices().size() == 18u);

    spline.stroked = true;
    const Mesh stroke = BuildShapeMesh3d(spline);
    CHECK(stroke.getName() == "spline stroke");
    CHECK(stroke.getVertices().size() == 32u);
}

TEST_CASE("ShapeMeshes baut eine Kachelebene als ein Mesh", "[shapes][meshbuilder][tilemap]") {
    // 2x2-Kachelplan aus einer 64x64-Textur mit vier 32x32-Quellen.
    const std::vector<Rectangle> sources{
        Rectangle{0.0f, 0.0f, 32.0f, 32.0f},  Rectangle{32.0f, 0.0f, 32.0f, 32.0f},
        Rectangle{0.0f, 32.0f, 32.0f, 32.0f}, Rectangle{32.0f, 32.0f, 32.0f, 32.0f},
    };

    const std::vector<ShapeTile> tiles =
        MakeShapeTiles(vec2(4.0f, 2.0f), vec2(2.0f, 2.0f), 2, 2, sources, vec2(64.0f, 64.0f));
    REQUIRE(tiles.size() == 4u);

    // Zielrechtecke folgen dem Raster, die UVs sind normalisiert.
    CHECK(tiles[0].destination == Rectangle(4.0f, 2.0f, 2.0f, 2.0f));
    CHECK(tiles[1].destination == Rectangle(6.0f, 2.0f, 2.0f, 2.0f));
    CHECK(tiles[2].destination == Rectangle(4.0f, 4.0f, 2.0f, 2.0f));
    CHECK(tiles[3].destination == Rectangle(6.0f, 4.0f, 2.0f, 2.0f));

    CHECK(tiles[0].uvMin == vec2(0.0f, 0.0f));
    CHECK(tiles[0].uvMax == vec2(0.5f, 0.5f));
    CHECK(tiles[1].uvMin == vec2(0.5f, 0.0f));
    CHECK(tiles[3].uvMax == vec2(1.0f, 1.0f));

    const Mesh mesh = BuildTilemapMesh(std::span<const ShapeTile>(tiles));
    CHECK(mesh.getName() == "tilemap");
    CHECK(mesh.getVertices().size() == 16u);
    CHECK(mesh.getIndices().size() == 24u);
    CHECK(IndicesInBounds(mesh));
    CHECK(MeshArea(mesh) == Catch::Approx(16.0f));

    // Die Kachel-UVs bleiben die Quellen-UVs und werden nicht auf die Mesh-Grenzen
    // umgerechnet.
    for (const MeshVertex& vertex : mesh.getVertices()) {
        const vec2 uv = vertex.getUv();
        CHECK(uv.x >= 0.0f);
        CHECK(uv.x <= 1.0f);
        CHECK(uv.y >= 0.0f);
        CHECK(uv.y <= 1.0f);
    }

    // Die Oberkante einer Kachel traegt die Oberkante der Quelle (uvMin.y).
    const auto& vertices = mesh.getVertices();
    CHECK(vertices[0].getUv().y == Catch::Approx(0.5f));
    CHECK(vertices[3].getUv().y == Catch::Approx(0.0f));

    // Standard-Tint ist weiss; ein gesetzter Tint landet als Vertex-Farbe im Mesh.
    CHECK(vertices[0].getColor() == WHITE.toVec4());
    std::vector<ShapeTile> tinted = tiles;
    tinted[0].tint = RED;
    const Mesh colored = BuildTilemapMesh(std::span<const ShapeTile>(tinted));
    REQUIRE(colored.getVertices().size() == 16u);
    CHECK(colored.getVertices()[0].getColor() == RED.toVec4());
    CHECK(colored.getVertices()[4].getColor() == WHITE.toVec4());

    // Kacheln ohne Flaeche entfallen.
    std::vector<ShapeTile> withGap = tiles;
    withGap[2].destination.width = 0.0f;
    const Mesh reduced = BuildTilemapMesh(std::span<const ShapeTile>(withGap));
    CHECK(reduced.getVertices().size() == 12u);
    CHECK(reduced.getIndices().size() == 18u);

    // Ueber die Form-Beschreibung: gleiche Kacheln, gleiches Mesh; andere Kacheln
    // sind eine andere Beschreibung.
    ShapeDescription description;
    description.kind = ShapeKind3d::Tilemap;
    description.tiles = tiles;

    const Mesh built = BuildShapeMesh3d(description);
    CHECK(built.getName() == "tilemap");
    CHECK(built.getVertices().size() == 16u);

    ShapeDescription other = description;
    other.tiles[1].uvMin = vec2(0.25f, 0.0f);
    CHECK_FALSE(description == other);

    ShapeDescription same = description;
    CHECK(description == same);

    // Entartete Angaben ergeben ein leeres Mesh.
    CHECK(BuildTilemapMesh({}).getVertices().empty());
    CHECK(MakeShapeTiles(vec2(0.0f), vec2(1.0f, 1.0f), 0, 4, sources, vec2(64.0f, 64.0f)).empty());
    CHECK(MakeShapeTiles(vec2(0.0f), vec2(1.0f, 1.0f), 2, 2, sources, vec2(0.0f, 0.0f)).empty());
}

TEST_CASE("ShapeMeshes baut ein Farb-Raster mit Vertex-Farben", "[shapes][meshbuilder][raster]") {
    // 4x2-Pixel: Zeile 0 zwei rote Pixel, Zeile 1 ein blaues, zwei gruene und ein
    // blaues Pixel. Laeufe gleicher Farbe werden zusammengefasst, transparente
    // Pixel entfallen.
    const std::vector<Color> pixels{
        RED, RED, BLANK, BLANK,
        BLUE, GREEN, GREEN, BLUE,
    };

    const Mesh mesh = BuildRasterMesh(std::span<const Color>(pixels), 4, 2, vec2(10.0f, 20.0f),
                                      2.0f);
    CHECK(mesh.getName() == "raster");
    CHECK(mesh.getVertices().size() == 16u);  // vier Laeufe
    CHECK(mesh.getIndices().size() == 24u);
    CHECK(IndicesInBounds(mesh));
    // Zwei rote Zellen, eine blaue, zwei gruene, eine blaue bei 2x2 Einheiten.
    CHECK(MeshArea(mesh) == Catch::Approx(24.0f));

    const auto& vertices = mesh.getVertices();
    CHECK(vertices[0].getColor() == RED.toVec4());
    CHECK(vertices[4].getColor() == BLUE.toVec4());
    CHECK(vertices[8].getColor() == GREEN.toVec4());
    CHECK(vertices[12].getColor() == BLUE.toVec4());

    // Ueber die Form-Beschreibung: gleiche Pixel, gleiches Mesh; andere Pixel
    // ergeben eine andere Beschreibung.
    ShapeDescription description;
    description.kind = ShapeKind3d::Raster;
    description.rasterWidth = 4;
    description.rasterHeight = 2;
    description.rasterOrigin = vec2(10.0f, 20.0f);
    description.rasterCellSize = 2.0f;
    description.pixels = pixels;

    const Mesh built = BuildShapeMesh3d(description);
    CHECK(built.getName() == "raster");
    CHECK(built.getVertices().size() == 16u);

    ShapeDescription other = description;
    other.pixels[1] = BLUE;
    CHECK_FALSE(description == other);

    // Entartete Angaben ergeben ein leeres Mesh.
    CHECK(BuildRasterMesh({}, 4, 2, vec2(0.0f), 1.0f).getVertices().empty());
    CHECK(BuildRasterMesh(std::span<const Color>(pixels), 4, 2, vec2(0.0f), 0.0f)
              .getVertices()
              .empty());
    CHECK(BuildRasterMesh(std::span<const Color>(pixels), 8, 8, vec2(0.0f), 1.0f)
              .getVertices()
              .empty());
}

TEST_CASE("ShapeMeshes bauen Linienzüge als Linienlisten", "[shapes][meshbuilder][segments]") {
    const Mesh line = BuildLineSegmentsMesh(vec2(0.0f, 0.0f), vec2(10.0f, 0.0f));
    CHECK(line.getName() == "line segments");
    CHECK(line.getVertices().size() == 2u);
    CHECK(line.getIndices().size() == 2u);
    CHECK(MeshArea(line) == 0.0f);

    // Entartete Linie: kein Segment, kein Mesh.
    CHECK(BuildLineSegmentsMesh(vec2(2.0f, 2.0f), vec2(2.0f, 2.0f)).getVertices().empty());

    const std::vector<vec2> points{vec2(0.0f, 0.0f), vec2(4.0f, 0.0f), vec2(4.0f, 4.0f)};

    const Mesh open = BuildPolylineSegmentsMesh(std::span<const vec2>(points), false);
    CHECK(open.getName() == "polyline segments");
    CHECK(open.getVertices().size() == 3u);
    CHECK(open.getIndices().size() == 4u);

    const Mesh closed = BuildPolylineSegmentsMesh(std::span<const vec2>(points), true);
    CHECK(closed.getIndices().size() == 6u);

    // Doppelte Punkte erzeugen keine Segmente, die anderen Segmente bleiben.
    const std::vector<vec2> doubled{vec2(0.0f, 0.0f), vec2(0.0f, 0.0f), vec2(3.0f, 0.0f)};
    const Mesh deduplicated = BuildPolylineSegmentsMesh(std::span<const vec2>(doubled), false);
    CHECK(deduplicated.getVertices().size() == 3u);
    CHECK(deduplicated.getIndices().size() == 2u);

    CHECK(BuildPolylineSegmentsMesh(std::span<const vec2>{}, true).getVertices().empty());

    // Ueber die Form-Beschreibung: duenne Linien bleiben Linienlisten, dicke werden
    // zu Maschenbaendern.
    ShapeDescription thin;
    thin.kind    = ShapeKind3d::Line;
    thin.outline = {vec2(0.0f, 0.0f), vec2(20.0f, 0.0f)};
    thin.style.width = 0.5f;

    const Mesh thinMesh = BuildShapeMesh3d(thin);
    CHECK(thinMesh.getName() == "line segments");
    CHECK(thinMesh.getVertices().size() == 2u);
    CHECK(thinMesh.getIndices().size() == 2u);

    thin.style.width = 4.0f;
    const Mesh wideMesh = BuildShapeMesh3d(thin);
    CHECK(wideMesh.getName() == "line");
    CHECK(wideMesh.getVertices().size() > 2u);

    ShapeDescription polyline;
    polyline.kind    = ShapeKind3d::Polyline;
    polyline.outline = points;
    polyline.closed  = true;
    polyline.style.width = 0.25f;

    const Mesh thinPolyline = BuildShapeMesh3d(polyline);
    CHECK(thinPolyline.getName() == "polyline segments");
    CHECK(thinPolyline.getIndices().size() == 6u);

    polyline.style.width = 2.0f;
    CHECK(BuildShapeMesh3d(polyline).getName() == "polyline");

    // Duenner Splinezug: abgetastete Kurve als Linienliste.
    ShapeDescription stroke;
    stroke.kind      = ShapeKind3d::Spline;
    stroke.outline   = {vec2(0.0f, 0.0f), vec2(10.0f, 4.0f), vec2(20.0f, 0.0f)};
    stroke.stroked   = true;
    stroke.catmullRom = true;
    stroke.segments  = 4;
    stroke.style.width = 1.0f;

    const Mesh thinStroke = BuildShapeMesh3d(stroke);
    CHECK(thinStroke.getName() == "spline segments");
    CHECK(thinStroke.getIndices().size() == (thinStroke.getVertices().size() - 1u) * 2u);

    stroke.style.width = 3.0f;
    CHECK(BuildShapeMesh3d(stroke).getName() == "spline stroke");

    // Duennes Strichmuster bleibt eine Linienliste: mehrere Striche, gerade
    // Indexzahl, Luecken zwischen den Strichen.
    ShapeDescription dashed;
    dashed.kind         = ShapeKind3d::Polyline;
    dashed.outline      = {vec2(0.0f, 0.0f), vec2(20.0f, 0.0f)};
    dashed.style.width     = 0.5f;
    dashed.style.dashed    = true;
    dashed.style.dashLength = 2.0f;
    dashed.style.gapLength  = 1.0f;

    const Mesh dashedMesh = BuildShapeMesh3d(dashed);
    CHECK(dashedMesh.getName() == "polyline segments");
    CHECK(dashedMesh.getIndices().size() % 2u == 0u);
    CHECK(dashedMesh.getIndices().size() > 2u);
    CHECK(dashedMesh.getVertices().size() > 2u);

    // Geschlossen: die Striche ueber den Nahtpunkt bleiben eine Linienliste.
    dashed.closed  = true;
    dashed.outline = {vec2(0.0f, 0.0f), vec2(10.0f, 0.0f), vec2(10.0f, 10.0f), vec2(0.0f, 10.0f)};
    const Mesh closedDashed = BuildShapeMesh3d(dashed);
    CHECK(closedDashed.getName() == "polyline segments");
    CHECK(closedDashed.getIndices().size() % 2u == 0u);
    CHECK(closedDashed.getIndices().size() > 2u);

    // Dicke Strichmuster bleiben Maschenbaender.
    dashed.style.width = 3.0f;
    CHECK(BuildShapeMesh3d(dashed).getName() == "polyline");
}
