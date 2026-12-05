// T19/T20: Dicke 2D-Linien mit Cap, Join und Strichmuster.
//
// Die Tests sammeln nur CPU-Geometrie in einem Batch2d und pruefen die daraus
// entstehenden Vertex- und Indexmengen. Duenne Linien (Breite <= 1) bleiben
// GL_LINES und ignorieren den Stil. Dicke Linien werden als Maschen expandiert;
// Round-Caps und Round-Joins erzeugen dabei mehr Geometrie als Butt und Bevel.

#include <catch_amalgamated.hpp>

#include <array>
#include <cmath>
#include <vector>

#include <sgl/LineStyle.hpp>
#include <sgl/Render2d.hpp>
#include <sgl/StaticBatch2d.hpp>

#include "gl/StrokeTessellate.hpp"

using namespace sgl;

namespace {

struct Collected {
    std::size_t commands{0};
    std::size_t vertices{0};
    std::size_t indices{0};
};

Collected CollectLine(const std::vector<vec2>& points, const LineStyle& style) {
    Batch2d batch;
    BeginBatch2d(&batch);
    DrawPolyline(points, WHITE, style);
    EndBatch2d();

    return {batch.getCommandCount(), batch.getVertexCount(), batch.getIndexCount()};
}

Collected CollectClosedLine(const std::vector<vec2>& points, const LineStyle& style) {
    Batch2d batch;
    BeginBatch2d(&batch);
    DrawPolygonLines(points, WHITE, style);
    EndBatch2d();

    return {batch.getCommandCount(), batch.getVertexCount(), batch.getIndexCount()};
}

LineStyle ThickStyle(const f32 width) {
    LineStyle style;
    style.width = width;
    return style;
}

// Rechtwinklige Polylinie mit drei Punkten und zwei Segmenten.
std::vector<vec2> CornerPath() {
    return {vec2(0.0f, 0.0f), vec2(100.0f, 0.0f), vec2(100.0f, 100.0f)};
}

}  // namespace

TEST_CASE("Duenne Linien ignorieren Cap und Join", "[lines][style]") {
    const std::vector<vec2> path = CornerPath();

    LineStyle thin;
    thin.width = 1.0f;
    thin.cap   = LineCap::Round;
    thin.join  = LineJoin::Round;

    Batch2d batch;
    BeginBatch2d(&batch);
    DrawLine(vec2(0.0f, 0.0f), vec2(40.0f, 0.0f), WHITE, thin);
    DrawPolyline(path, WHITE, thin);
    EndBatch2d();

    // Eine Linie und eine Polylinie: je ein Kommando, je zwei Indizes pro Segment.
    CHECK(batch.getCommandCount() == 2u);
    CHECK(batch.getVertexCount() == 5u);
    CHECK(batch.getIndexCount() == 6u);
}

TEST_CASE("Dicke Linie ohne Cap und Join", "[lines][style]") {
    Batch2d batch;
    BeginBatch2d(&batch);
    DrawLine(vec2(0.0f, 0.0f), vec2(60.0f, 0.0f), WHITE, ThickStyle(4.0f));
    EndBatch2d();

    CHECK(batch.getCommandCount() == 1u);
    CHECK(batch.getVertexCount() == 4u);
    CHECK(batch.getIndexCount() == 6u);
}

TEST_CASE("Joins erzeugen je nach Stil mehr Geometrie", "[lines][style]") {
    const std::vector<vec2> path = CornerPath();

    LineStyle miter = ThickStyle(10.0f);
    miter.join      = LineJoin::Miter;
    miter.miterLimit = 4.0f;

    LineStyle bevel = miter;
    bevel.join      = LineJoin::Bevel;

    LineStyle round = miter;
    round.join      = LineJoin::Round;

    const Collected miterResult = CollectLine(path, miter);
    const Collected bevelResult = CollectLine(path, bevel);
    const Collected roundResult = CollectLine(path, round);

    // Zwei Segmente als Dreiecksstreifen: acht Eckpunkte, zwolf Indizes.
    CHECK(miterResult.commands == 1u);
    CHECK(miterResult.vertices == 8u);
    CHECK(miterResult.indices == 12u);

    // Bevel fuellt die Luecke zwischen den Aussenseiten mit einem Dreieck.
    CHECK(bevelResult.vertices == 11u);
    CHECK(bevelResult.indices == 15u);

    // Round fuellt dieselbe Luecke mit einem Kreisbogen.
    CHECK(roundResult.vertices > bevelResult.vertices);
    CHECK(roundResult.indices > bevelResult.indices);
}

TEST_CASE("Miter-Limit macht aus dem Spitzwinkel ein Bevel", "[lines][style]") {
    const std::vector<vec2> path = CornerPath();

    LineStyle miter = ThickStyle(10.0f);
    miter.join      = LineJoin::Miter;
    miter.miterLimit = 4.0f;

    LineStyle limited = miter;
    limited.miterLimit = 1.0f;

    LineStyle bevel = miter;
    bevel.join      = LineJoin::Bevel;

    const Collected miterResult = CollectLine(path, miter);
    const Collected limitedResult = CollectLine(path, limited);
    const Collected bevelResult = CollectLine(path, bevel);

    // An einem rechten Winkel ist die Spitzwinkel-Laenge das 1,41-fache der
    // halben Breite. Ab miterLimit 1 ist das nicht mehr erlaubt.
    CHECK(limitedResult.vertices == bevelResult.vertices);
    CHECK(limitedResult.indices == bevelResult.indices);
    CHECK(limitedResult.vertices > miterResult.vertices);
}

TEST_CASE("Caps erzeugen Geometrie nur an offenen Enden", "[lines][style]") {
    const std::vector<vec2> openPath = {vec2(0.0f, 0.0f), vec2(60.0f, 0.0f)};
    const std::vector<vec2> square   = {
        vec2(0.0f, 0.0f), vec2(60.0f, 0.0f), vec2(60.0f, 60.0f), vec2(0.0f, 60.0f),
    };

    LineStyle butt = ThickStyle(6.0f);
    butt.cap       = LineCap::Butt;

    LineStyle squareCap = butt;
    squareCap.cap       = LineCap::Square;

    LineStyle roundCap = butt;
    roundCap.cap       = LineCap::Round;

    const Collected buttResult   = CollectLine(openPath, butt);
    const Collected squareResult = CollectLine(openPath, squareCap);
    const Collected roundResult  = CollectLine(openPath, roundCap);

    CHECK(buttResult.vertices == 4u);
    CHECK(squareResult.vertices == 4u);
    CHECK(roundResult.vertices > buttResult.vertices);

    // Ein geschlossener Zug hat keine offenen Enden, also auch keine Caps.
    const Collected closed = CollectClosedLine(square, roundCap);
    CHECK(closed.commands == 1u);
    CHECK(closed.vertices == 16u);
    CHECK(closed.indices == 24u);

    // Derselbe Zug offen gezeichnet: drei Segmente und zwei Round-Caps.
    const Collected opened = CollectLine(square, roundCap);
    CHECK(opened.vertices > closed.vertices);
    CHECK(opened.indices > closed.indices);
}

TEST_CASE("Strichmuster laesst die Luecken aus", "[lines][style]") {
    const std::vector<vec2> path = {vec2(0.0f, 0.0f), vec2(100.0f, 0.0f), vec2(200.0f, 0.0f)};

    LineStyle solid = ThickStyle(4.0f);
    solid.dashed   = true;
    solid.gapLength = 0.0f;

    LineStyle dashed = ThickStyle(4.0f);
    dashed.dashed    = true;
    dashed.dashLength = 20.0f;
    dashed.gapLength  = 10.0f;

    const Collected solidResult = CollectLine(path, solid);
    const Collected dashedResult = CollectLine(path, dashed);

    // Ohne Luecke entsteht dieselbe Geometrie wie ohne Strichmuster.
    CHECK(dashedResult.commands == 1u);
    CHECK(solidResult.vertices == 8u);
    CHECK(solidResult.indices == 12u);

    // Mit Luecken entstehen mehrere Striche, aber weniger Geometrie pro Strich.
    CHECK(dashedResult.vertices > solidResult.vertices);
    CHECK(dashedResult.indices > solidResult.indices);

    LineStyle longDash = dashed;
    longDash.dashLength = 400.0f;

    const Collected longResult = CollectLine(path, longDash);
    CHECK(longResult.vertices == solidResult.vertices);
    CHECK(longResult.indices == solidResult.indices);
}

TEST_CASE("Entartete Linien erzeugen keine Geometrie", "[lines][style]") {
    const LineStyle style = ThickStyle(5.0f);

    Batch2d batch;
    BeginBatch2d(&batch);

    const std::vector<vec2> singlePoint{vec2(1.0f, 1.0f)};
    const std::vector<vec2> samePoint{vec2(2.0f, 2.0f), vec2(2.0f, 2.0f)};

    DrawLine(vec2(3.0f, 3.0f), vec2(3.0f, 3.0f), WHITE, style);
    DrawPolyline(std::span<const vec2>{}, WHITE, style);
    DrawPolyline(singlePoint, WHITE, style);
    DrawPolyline(samePoint, WHITE, style);
    DrawPolygonLines(samePoint, WHITE, style);

    EndBatch2d();

    CHECK(batch.isEmpty());
    CHECK(batch.getCommandCount() == 0u);
    CHECK(batch.getVertexCount() == 0u);
    CHECK(batch.getIndexCount() == 0u);
}

TEST_CASE("Kehren und Nullbreite brechen nicht ab", "[lines][style]") {
    const std::vector<vec2> turnaround = {vec2(0.0f, 0.0f), vec2(50.0f, 0.0f), vec2(0.0f, 0.0f)};

    LineStyle turnaroundStyle = ThickStyle(6.0f);
    turnaroundStyle.join      = LineJoin::Round;

    const Collected turnaroundResult = CollectLine(turnaround, turnaroundStyle);
    CHECK(turnaroundResult.commands == 1u);
    CHECK(turnaroundResult.vertices > 0u);
    CHECK(turnaroundResult.indices > 0u);

    LineStyle zeroWidth;
    zeroWidth.width = 0.0f;

    const Collected zeroResult = CollectLine(CornerPath(), zeroWidth);
    CHECK(zeroResult.commands == 1u);
    CHECK(zeroResult.vertices == 3u);
    CHECK(zeroResult.indices == 4u);
}

TEST_CASE("StaticBatch2d baut Linien mit Stil", "[lines][style][staticbatch]") {
    StaticBatch2d batch;

    LineStyle road = ThickStyle(6.0f);
    road.cap       = LineCap::Round;
    road.join      = LineJoin::Round;

    LineStyle outline = ThickStyle(2.0f);
    outline.join      = LineJoin::Bevel;

    batch.addLine(vec2(0.0f, 0.0f), vec2(40.0f, 10.0f), WHITE, road);
    batch.addPolyline(CornerPath(), WHITE, road);
    batch.addPolygonOutline(std::vector<vec2>{
        vec2(0.0f, 0.0f), vec2(30.0f, 0.0f), vec2(30.0f, 30.0f), vec2(0.0f, 30.0f)}, WHITE,
        outline);

    CHECK(batch.isDirty());
    batch.build();
    CHECK_FALSE(batch.isDirty());

    const std::size_t commands = batch.commandCount();
    const std::size_t vertices = batch.vertexCount();
    const std::size_t indices  = batch.indexCount();

    CHECK(commands == 3u);
    CHECK(vertices > 0u);
    CHECK(indices > 0u);

    batch.build();
    CHECK(batch.commandCount() == commands);
    CHECK(batch.vertexCount() == vertices);
    CHECK(batch.indexCount() == indices);

    batch.addPolygonOutline(std::vector<vec2>{vec2(0.0f, 0.0f), vec2(2.0f, 2.0f)}, WHITE, 1.0f);
    CHECK(batch.isDirty());
    batch.build();
    CHECK(batch.commandCount() == commands + 1u);
}

TEST_CASE("Wendepunkt verdrillt den Linienstreifen nicht", "[lines][style]") {
    // Flache Sinuswelle: die Kruemmung wechselt das Vorzeichen. Der Tessellator
    // darf die beiden Kantenbahnen an einem Wendepunkt nicht vertauschen, sonst
    // entstehen verdrehte Vierecke und die Linie wirkt dort schmaler.
    std::vector<vec2> path;
    path.reserve(41);
    for (i32 i = 0; i <= 40; ++i) {
        const f32 x = static_cast<f32>(i) * 5.0f;
        path.emplace_back(x, std::sin(x * 0.03f) * 20.0f);
    }

    const LineStyle style = ThickStyle(5.0f);
    detail::StrokeGeometry geometry;
    detail::TessellateStroke(std::span<const vec2>(path), false, style, geometry);

    // Miter-Joins und Butt-Caps erzeugen nur die Vierecke der Segmente. Beide
    // Dreiecke eines Vierecks muessen dieselbe Orientierung haben; eine
    // Verdrehung wuerde das Vorzeichen des zweiten Dreiecks umkehren.
    const std::size_t segmentTriangles = (path.size() - 1u) * 2u;
    REQUIRE(geometry.indices.size() >= segmentTriangles * 3u);

    i32 previousSign = 0;
    for (std::size_t triangle = 0; triangle < segmentTriangles; ++triangle) {
        const vec2 a = geometry.positions[geometry.indices[(triangle * 3u) + 0u]];
        const vec2 b = geometry.positions[geometry.indices[(triangle * 3u) + 1u]];
        const vec2 c = geometry.positions[geometry.indices[(triangle * 3u) + 2u]];

        const f32 area = ((b.x - a.x) * (c.y - a.y)) - ((b.y - a.y) * (c.x - a.x));
        REQUIRE(std::abs(area) > 1e-4f);

        const i32 sign = area > 0.0f ? 1 : -1;
        if (previousSign != 0) CHECK(sign == previousSign);
        previousSign = sign;
    }
}

TEST_CASE("Linien-Tessellation liefert Kantenkoordinaten fuer AA", "[lines][style][aa]") {
    LineStyle style = ThickStyle(8.0f);
    CHECK(style.antialias);

    const std::array<vec2, 2> points{vec2(0.0f, 0.0f), vec2(100.0f, 0.0f)};
    detail::StrokeGeometry geometry;
    detail::TessellateStroke(std::span<const vec2>(points), false, style, geometry);

    REQUIRE_FALSE(geometry.positions.empty());
    REQUIRE(geometry.local.size() == geometry.positions.size());

    bool hasOuter = false;
    bool hasInner = false;
    for (const vec2& local : geometry.local) {
        if (local.x >= 0.999f) hasOuter = true;
        if (local.x <= -0.999f) hasInner = true;

        // Die Querkoordinate bleibt im normierten Bereich.
        CHECK(local.x >= -1.0f);
        CHECK(local.x <= 1.0f);
    }

    // Aussenseite und Innenseite sind markiert.
    CHECK(hasOuter);
    CHECK(hasInner);

    // antialias = false aendert die Geometrie nicht, nur der Renderer waehlt den
    // harten Pfad (mode 0 statt 5).
    LineStyle hard = style;
    hard.antialias = false;
    CHECK_FALSE(hard == style);

    detail::StrokeGeometry hardGeometry;
    detail::TessellateStroke(std::span<const vec2>(points), false, hard, hardGeometry);
    CHECK(hardGeometry.positions.size() == geometry.positions.size());
    CHECK(hardGeometry.indices.size() == geometry.indices.size());
}
