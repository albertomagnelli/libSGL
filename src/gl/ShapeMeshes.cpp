#include <sgl/ShapeMeshes.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include <mapbox/earcut.hpp>

#include "gl/StrokeTessellate.hpp"

namespace sgl {

namespace {

constexpr f32 kDegreesToRadians = 3.14159265358979323846f / 180.0f;
constexpr f32 kEpsilon = 1e-6f;

i32 ClampSegments(const i32 requested, const i32 fallback, const i32 maximum) {
    return std::clamp(requested > 0 ? requested : fallback, 3, maximum);
}

// Fertigstellung: Name, Normal +Z, Tangente +X. Die UVs liegen im Bereich 0..1
// und folgen den Mesh-Grenzen; der Spline behaelt seine Bogenlaengen-UVs.
Mesh FinishMesh(std::vector<MeshVertex> vertices, std::vector<u32> indices,
                const std::string_view name, const bool rewriteUv = true) {
    f32 minX = 0.0f, minY = 0.0f, maxX = 0.0f, maxY = 0.0f;
    for (std::size_t index = 0; index < vertices.size(); ++index) {
        const vec3& position = vertices[index].getPosition();
        if (index == 0) {
            minX = maxX = position.x;
            minY = maxY = position.y;
            continue;
        }
        minX = std::min(minX, position.x);
        minY = std::min(minY, position.y);
        maxX = std::max(maxX, position.x);
        maxY = std::max(maxY, position.y);
    }

    const f32 spanX = maxX - minX;
    const f32 spanY = maxY - minY;
    for (auto& vertex : vertices) {
        if (rewriteUv) {
            const vec3& position = vertex.getPosition();
            const f32 u = spanX > kEpsilon ? (position.x - minX) / spanX : 0.5f;
            const f32 v = spanY > kEpsilon ? (position.y - minY) / spanY : 0.5f;
            vertex.setUv(vec2(u, v));
        }
        vertex.setNormal(vec3(0.0f, 0.0f, 1.0f));
        vertex.setTangent(vec4(1.0f, 0.0f, 0.0f, 1.0f));
    }

    Mesh mesh;
    mesh.setName(std::string(name));
    mesh.setVertices(std::move(vertices));
    mesh.setIndices(std::move(indices));
    return mesh;
}

// Facher ueber einer Punktkette (Grenzkontur eines konvexen Umrisses).
Mesh BuildFanMesh(const std::vector<vec2>& points, const std::string_view name) {
    if (points.size() < 3) return {};

    std::vector<MeshVertex> vertices;
    vertices.reserve(points.size());
    for (const vec2& point : points) {
        MeshVertex vertex;
        vertex.setPosition(vec3(point.x, point.y, 0.0f));
        vertices.push_back(vertex);
    }

    std::vector<u32> indices;
    indices.reserve((static_cast<u32>(points.size()) - 2u) * 3u);
    for (u32 i = 1u; i + 1u < static_cast<u32>(points.size()); ++i) {
        indices.push_back(0u);
        indices.push_back(i);
        indices.push_back(i + 1u);
    }

    return FinishMesh(std::move(vertices), std::move(indices), name);
}

vec2 CubicPoint(const vec2 p0, const vec2 p1, const vec2 p2, const vec2 p3, const f32 t) {
    const f32 u  = 1.0f - t;
    const f32 uu = u * u;
    const f32 tt = t * t;

    return (p0 * (uu * u)) + (p1 * (3.0f * uu * t)) + (p2 * (3.0f * u * tt)) +
           (p3 * (tt * t));
}

void AppendCubicSamples(std::vector<vec2>& samples, const vec2 p0, const vec2 p1,
                        const vec2 p2, const vec2 p3, const i32 segments) {
    for (i32 i = 0; i < segments; ++i) {
        const f32 t = static_cast<f32>(i) / static_cast<f32>(segments);
        samples.push_back(CubicPoint(p0, p1, p2, p3, t));
    }
}

std::vector<vec2> FlattenBezierSamples(const std::span<const vec2> points, const i32 segments) {
    std::vector<vec2> samples;
    const std::size_t curveCount = (points.size() - 1) / 3;
    samples.reserve((curveCount * static_cast<std::size_t>(segments)) + 1);

    for (std::size_t i = 0; i + 3 < points.size(); i += 3) {
        AppendCubicSamples(samples, points[i], points[i + 1], points[i + 2], points[i + 3],
                           segments);
    }
    samples.push_back(points.back());
    return samples;
}

std::vector<vec2> FlattenCatmullRomSamples(const std::span<const vec2> points, const i32 segments) {
    const std::size_t count = points.size();

    std::vector<vec2> samples;
    samples.reserve(((count - 1) * static_cast<std::size_t>(segments)) + 1);

    for (std::size_t i = 0; i + 1 < count; ++i) {
        // Gespiegelte Geisterpunkte an den Enden halten die Tangente stetig.
        const vec2 p0 = (i > 0) ? points[i - 1] : ((points[0] * 2.0f) - points[1]);
        const vec2 p1 = points[i];
        const vec2 p2 = points[i + 1];
        const vec2 p3 =
            (i + 2 < count) ? points[i + 2] : ((points[count - 1] * 2.0f) - points[count - 2]);

        const vec2 control1 = p1 + ((p2 - p0) / 6.0f);
        const vec2 control2 = p2 - ((p3 - p1) / 6.0f);

        AppendCubicSamples(samples, p1, control1, control2, p2, segments);
    }
    samples.push_back(points.back());
    return samples;
}

}  // namespace

Mesh BuildRectangleMesh(const Rectangle rectangle, const std::string_view name) {
    if ((rectangle.width <= 0.0f) || (rectangle.height <= 0.0f)) return {};

    // Gegen den Uhrzeigersinn, damit die Dreiecke von +Z aus vorn orientiert sind.
    return BuildFanMesh({
        vec2(rectangle.x, rectangle.y),
        vec2(rectangle.x, rectangle.y + rectangle.height),
        vec2(rectangle.x + rectangle.width, rectangle.y + rectangle.height),
        vec2(rectangle.x + rectangle.width, rectangle.y),
    }, name);
}

Mesh BuildCircleMesh(const vec2 center, const f32 radius, const i32 segments,
                     const std::string_view name) {
    if (radius <= kEpsilon) return {};

    const i32 count = ClampSegments(segments, 32, 128);

    std::vector<vec2> points;
    points.reserve(static_cast<std::size_t>(count));
    for (i32 i = 0; i < count; ++i) {
        const f32 angle = 2.0f * 3.14159265358979323846f * static_cast<f32>(i) /
                          static_cast<f32>(count);
        points.push_back(center + vec2(std::cos(angle) * radius, std::sin(angle) * radius));
    }

    return BuildFanMesh(points, name);
}

Mesh BuildEllipseMesh(const vec2 center, const f32 radiusX, const f32 radiusY,
                      const f32 rotationDegrees, const i32 segments, const std::string_view name) {
    if ((radiusX <= kEpsilon) || (radiusY <= kEpsilon)) return {};

    const i32 count = ClampSegments(segments, 32, 128);
    const f32 rotation = rotationDegrees * kDegreesToRadians;
    const f32 cosRotation = std::cos(rotation);
    const f32 sinRotation = std::sin(rotation);

    std::vector<vec2> points;
    points.reserve(static_cast<std::size_t>(count));
    for (i32 i = 0; i < count; ++i) {
        const f32 angle = 2.0f * 3.14159265358979323846f * static_cast<f32>(i) /
                          static_cast<f32>(count);
        const f32 x = std::cos(angle) * radiusX;
        const f32 y = std::sin(angle) * radiusY;
        points.push_back(center + vec2((x * cosRotation) - (y * sinRotation),
                                       (x * sinRotation) + (y * cosRotation)));
    }

    return BuildFanMesh(points, name);
}

Mesh BuildPolygonMesh(const std::span<const vec2> outline,
                      const std::span<const std::span<const vec2>> holes,
                      const std::string_view name) {
    if (outline.size() < 3) return {};

    std::vector<std::vector<std::array<f64, 2>>> rings;
    rings.reserve(1 + holes.size());

    const auto addRing = [&rings](const std::span<const vec2> ring) {
        if (ring.size() < 3) return;

        std::vector<std::array<f64, 2>> points;
        points.reserve(ring.size());
        for (const vec2& point : ring) {
            points.push_back({static_cast<f64>(point.x), static_cast<f64>(point.y)});
        }
        rings.push_back(std::move(points));
    };

    addRing(outline);
    for (const std::span<const vec2> hole : holes) addRing(hole);

    const std::vector<u32> triangles = mapbox::earcut<u32>(rings);
    if (triangles.empty()) return {};

    std::vector<MeshVertex> vertices;
    for (const auto& ring : rings) {
        for (const auto& point : ring) {
            MeshVertex vertex;
            vertex.setPosition(vec3(static_cast<f32>(point[0]), static_cast<f32>(point[1]), 0.0f));
            vertices.push_back(vertex);
        }
    }

    return FinishMesh(std::move(vertices), triangles, name);
}

Mesh BuildSplineMesh(const std::span<const vec2> points, const f32 thickness,
                     const bool catmullRom, const i32 segmentsPerCurve,
                     const std::string_view name) {
    if (points.size() < 2) return {};
    if (!catmullRom && ((points.size() < 4) || ((points.size() - 1) % 3 != 0))) return {};

    const i32 segments = ClampSegments(segmentsPerCurve, 32, 256);
    const std::vector<vec2> samples =
        catmullRom ? FlattenCatmullRomSamples(points, segments)
                   : FlattenBezierSamples(points, segments);
    if (samples.size() < 2) return {};

    const f32 half = (thickness > kEpsilon ? thickness : 1.0f) * 0.5f;

    // Randnormalen aus der Richtung der benachbarten Stuetzstellen.
    const std::size_t count = samples.size();
    std::vector<vec2> normals(count);
    for (std::size_t i = 0; i < count; ++i) {
        const vec2 previous = samples[i > 0 ? i - 1 : i];
        const vec2 next     = samples[i + 1 < count ? i + 1 : i];
        const vec2 delta    = next - previous;
        const f32  length   = std::sqrt((delta.x * delta.x) + (delta.y * delta.y));

        normals[i] = length > kEpsilon ? vec2(-delta.y / length, delta.x / length) : vec2(0.0f, 1.0f);
    }

    // Bogenlaenge als UV-Parameter entlang des Streifens.
    std::vector<f32> arcLength(count, 0.0f);
    for (std::size_t i = 1; i < count; ++i) {
        const vec2 delta = samples[i] - samples[i - 1];
        arcLength[i] = arcLength[i - 1] + std::sqrt((delta.x * delta.x) + (delta.y * delta.y));
    }
    const f32 totalLength = arcLength[count - 1];

    std::vector<MeshVertex> vertices;
    vertices.reserve(count * 2u);
    for (std::size_t i = 0; i < count; ++i) {
        const f32 u = totalLength > kEpsilon ? arcLength[i] / totalLength : 0.5f;

        MeshVertex left;
        left.setPosition(vec3(samples[i].x + (normals[i].x * half),
                              samples[i].y + (normals[i].y * half), 0.0f));
        left.setUv(vec2(u, 0.0f));
        vertices.push_back(left);

        MeshVertex right;
        right.setPosition(vec3(samples[i].x - (normals[i].x * half),
                               samples[i].y - (normals[i].y * half), 0.0f));
        right.setUv(vec2(u, 1.0f));
        vertices.push_back(right);
    }

    std::vector<u32> indices;
    indices.reserve((count - 1) * 6u);
    for (std::size_t i = 0; i + 1 < count; ++i) {
        const u32 base = static_cast<u32>(i * 2u);
        indices.push_back(base + 0u);
        indices.push_back(base + 1u);
        indices.push_back(base + 3u);
        indices.push_back(base + 0u);
        indices.push_back(base + 3u);
        indices.push_back(base + 2u);
    }

    return FinishMesh(std::move(vertices), std::move(indices), name, false);
}

// Linienzug als Mesh: die Dreiecke kommen aus derselben Tessellation wie die
// dynamischen 2D-Linien, damit statische und dynamische Linien gleich aussehen.
Mesh BuildStrokeMesh(const std::span<const vec2> points, const bool closed,
                     const LineStyle& style, const std::string_view name) {
    const f32 width = style.width > 0.0f ? style.width : 1.0f;

    detail::StrokeGeometry geometry;
    detail::TessellateStroke(points, closed, detail::WithWidth(style, width), geometry);
    if (geometry.indices.empty()) return {};

    std::vector<MeshVertex> vertices;
    vertices.reserve(geometry.positions.size());
    for (const vec2& position : geometry.positions) {
        MeshVertex vertex;
        vertex.setPosition(vec3(position.x, position.y, 0.0f));
        vertices.push_back(vertex);
    }

    return FinishMesh(std::move(vertices), std::move(geometry.indices), name);
}

Mesh BuildLineMesh(const vec2 from, const vec2 to, const LineStyle& style,
                   const std::string_view name) {
    const std::array<vec2, 2> points{from, to};
    return BuildStrokeMesh(std::span<const vec2>(points), false, style, name);
}

Mesh BuildPolylineMesh(const std::span<const vec2> points, const LineStyle& style,
                       const bool closed, const std::string_view name) {
    return BuildStrokeMesh(points, closed, style, name);
}

Mesh BuildSplineStrokeMesh(const std::span<const vec2> points, const LineStyle& style,
                           const bool catmullRom, const i32 segmentsPerCurve,
                           const std::string_view name) {
    if (points.size() < 2) return {};
    if (!catmullRom && ((points.size() < 4) || ((points.size() - 1) % 3 != 0))) return {};

    const i32 segments = ClampSegments(segmentsPerCurve, 32, 256);
    const std::vector<vec2> samples =
        catmullRom ? FlattenCatmullRomSamples(points, segments)
                   : FlattenBezierSamples(points, segments);

    return BuildStrokeMesh(std::span<const vec2>(samples), false, style, name);
}

// Linienzug als Linienliste: ein Vertex pro Punkt, je zwei Indizes pro Segment.
Mesh BuildSegmentsMesh(const std::vector<vec2>& points, const bool closed,
                       const std::string_view name) {
    if (points.size() < 2) return {};

    const auto distinct = [](const vec2 a, const vec2 b) {
        return std::abs(a.x - b.x) > kEpsilon || std::abs(a.y - b.y) > kEpsilon;
    };

    std::vector<MeshVertex> vertices;
    vertices.reserve(points.size());
    for (const vec2& point : points) {
        MeshVertex vertex;
        vertex.setPosition(vec3(point.x, point.y, 0.0f));
        vertices.push_back(vertex);
    }

    std::vector<u32> indices;
    indices.reserve(points.size() * 2u);
    for (u32 i = 0; i + 1u < static_cast<u32>(points.size()); ++i) {
        if (!distinct(points[i], points[i + 1u])) continue;
        indices.push_back(i);
        indices.push_back(i + 1u);
    }

    if (closed && points.size() >= 3 && distinct(points.back(), points[0])) {
        indices.push_back(static_cast<u32>(points.size()) - 1u);
        indices.push_back(0u);
    }

    if (indices.empty()) return {};
    return FinishMesh(std::move(vertices), std::move(indices), name);
}

Mesh BuildTilemapMesh(std::span<const ShapeTile> tiles, const std::string_view name) {
    std::vector<MeshVertex> vertices;
    std::vector<u32> indices;
    vertices.reserve(tiles.size() * 4u);
    indices.reserve(tiles.size() * 6u);

    for (const ShapeTile& tile : tiles) {
        const f32 x = tile.destination.x;
        const f32 y = tile.destination.y;
        const f32 width = tile.destination.width;
        const f32 height = tile.destination.height;
        if (width <= kEpsilon || height <= kEpsilon) continue;

        const u32 base = static_cast<u32>(vertices.size());
        const vec4 rgba = tile.tint.toVec4();

        const auto addCorner = [&vertices, &rgba](const f32 x, const f32 y, const f32 u, const f32 v) {
            MeshVertex vertex;
            vertex.setPosition(vec3(x, y, 0.0f));
            vertex.setUv(vec2(u, v));
            vertex.setColor(rgba);
            vertices.push_back(vertex);
        };

        // Gegen den Uhrzeigersinn von +Z aus gesehen; die UV-Kante uvMin.y ist
        // die Oberkante der Quelle.
        addCorner(x, y, tile.uvMin.x, tile.uvMax.y);
        addCorner(x + width, y, tile.uvMax.x, tile.uvMax.y);
        addCorner(x + width, y + height, tile.uvMax.x, tile.uvMin.y);
        addCorner(x, y + height, tile.uvMin.x, tile.uvMin.y);

        indices.push_back(base);
        indices.push_back(base + 1u);
        indices.push_back(base + 2u);
        indices.push_back(base);
        indices.push_back(base + 2u);
        indices.push_back(base + 3u);
    }

    // Die Kachel-UVs kommen aus der Quelle und werden nicht auf die Mesh-Grenzen
    // umgerechnet.
    return FinishMesh(std::move(vertices), std::move(indices), name, false);
}

Mesh BuildRasterMesh(const std::span<const Color> pixels, const i32 width, const i32 height,
                     const vec2 origin, const f32 cellSize, const std::string_view name) {
    if (width <= 0 || height <= 0 || cellSize <= kEpsilon) return {};

    const std::size_t needed =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (pixels.size() < needed) return {};

    std::vector<MeshVertex> vertices;
    std::vector<u32>        indices;

    const auto addQuad = [&vertices, &indices](const f32 x, const f32 y, const f32 w,
                                               const f32 h, const Color color) {
        const u32 base = static_cast<u32>(vertices.size());
        const vec4 rgba = color.toVec4();

        const auto addCorner = [&vertices, &rgba](const f32 px, const f32 py) {
            MeshVertex vertex;
            vertex.setPosition(vec3(px, py, 0.0f));
            vertex.setColor(rgba);
            vertices.push_back(vertex);
        };

        addCorner(x, y);
        addCorner(x + w, y);
        addCorner(x + w, y + h);
        addCorner(x, y + h);

        indices.push_back(base);
        indices.push_back(base + 1u);
        indices.push_back(base + 2u);
        indices.push_back(base);
        indices.push_back(base + 2u);
        indices.push_back(base + 3u);
    };

    // Zeilenweise Laeufe gleicher Farbe; transparente Pixel entfallen. Zeile 0
    // beginnt bei origin.y, die Zeilen wachsen wie bei MakeShapeTiles nach +y.
    for (i32 row = 0; row < height; ++row) {
        i32 column = 0;
        while (column < width) {
            const std::size_t index = static_cast<std::size_t>(row) *
                                          static_cast<std::size_t>(width) +
                                      static_cast<std::size_t>(column);
            const Color color = pixels[index];
            i32 end = column + 1;
            if (color.a != 0) {
                while (end < width) {
                    const std::size_t next = static_cast<std::size_t>(row) *
                                                 static_cast<std::size_t>(width) +
                                             static_cast<std::size_t>(end);
                    if (!(pixels[next] == color)) break;
                    ++end;
                }

                const f32 x = origin.x + static_cast<f32>(column) * cellSize;
                const f32 y = origin.y + static_cast<f32>(row) * cellSize;
                addQuad(x, y, static_cast<f32>(end - column) * cellSize, cellSize, color);
            }
            column = end;
        }
    }

    if (indices.empty()) return {};
    return FinishMesh(std::move(vertices), std::move(indices), name);
}

std::vector<ShapeTile> MakeShapeTiles(const vec2 origin, const vec2 tileSize, const i32 columns,
                                      const i32 rows, std::span<const Rectangle> sources,
                                      const vec2 textureSize) {
    std::vector<ShapeTile> tiles;
    if (columns <= 0 || rows <= 0 || tileSize.x <= 0.0f || tileSize.y <= 0.0f ||
        textureSize.x <= 0.0f || textureSize.y <= 0.0f) {
        return tiles;
    }

    const i32 count = columns * rows;
    tiles.reserve(static_cast<std::size_t>(count));

    for (i32 row = 0; row < rows; ++row) {
        for (i32 column = 0; column < columns; ++column) {
            const std::size_t index = static_cast<std::size_t>(row) *
                                          static_cast<std::size_t>(columns) +
                                      static_cast<std::size_t>(column);
            if (index >= sources.size()) break;

            const Rectangle& source = sources[index];

            ShapeTile tile;
            tile.destination = Rectangle{
                origin.x + static_cast<f32>(column) * tileSize.x,
                origin.y + static_cast<f32>(row) * tileSize.y, tileSize.x, tileSize.y};
            tile.uvMin = vec2(source.x / textureSize.x, source.y / textureSize.y);
            tile.uvMax = vec2((source.x + source.width) / textureSize.x,
                              (source.y + source.height) / textureSize.y);
            tiles.push_back(tile);
        }
    }

    return tiles;
}

// Strichmuster als Linienliste: dieselbe Bogenlaengen-Zerlegung wie der
// 2D-Tessellator, jeder Strich eine eigene Segmentkette.
Mesh BuildDashedSegmentsMesh(const std::vector<vec2>& points, const bool closed,
                             const LineStyle& style, const std::string_view name) {
    const f32 dash = std::max(style.dashLength, 1e-4f);
    const f32 gap  = style.gapLength;
    if (gap <= kEpsilon) return BuildSegmentsMesh(points, closed, name);

    std::vector<vec2> path = points;
    if (closed && path.size() >= 3) path.push_back(path.front());
    if (path.size() < 2) return {};

    std::vector<std::vector<vec2>> runs;
    std::vector<vec2> run;
    run.push_back(path[0]);

    f32 remaining = dash;
    bool drawing  = true;

    const std::size_t segmentCount = closed ? path.size() : path.size() - 1;
    for (std::size_t i = 0; i < segmentCount; ++i) {
        const vec2 from = path[i];
        const vec2 to   = path[(i + 1) % path.size()];
        const vec2 delta = to - from;
        const f32  length = glm::length(delta);
        if (length <= kEpsilon) continue;

        const vec2 direction = delta / length;
        f32        travelled = 0.0f;

        while (travelled < (length - kEpsilon)) {
            const f32 available = length - travelled;
            if (remaining <= (available + kEpsilon)) {
                const vec2 cut = from + (direction * (travelled + remaining));
                if (drawing) {
                    run.push_back(cut);
                    if (run.size() >= 2) runs.push_back(run);
                    run.clear();
                    run.push_back(cut);
                }
                travelled += remaining;
                remaining  = drawing ? gap : dash;
                drawing    = !drawing;
            } else {
                if (drawing) run.push_back(to);
                remaining -= available;
                travelled  = length;
            }
        }
    }

    if (drawing && run.size() >= 2) runs.push_back(std::move(run));

    if (closed && runs.size() > 1) {
        const std::vector<vec2>& tail = runs.back();
        std::vector<vec2>&       head = runs.front();
        if (tail.back() == head.front()) {
            std::vector<vec2> merged = tail;
            merged.insert(merged.end(), head.begin() + 1, head.end());
            head = std::move(merged);
            runs.pop_back();
        }
    }

    std::vector<MeshVertex> vertices;
    std::vector<u32>        indices;
    for (const std::vector<vec2>& strokeRun : runs) {
        if (strokeRun.size() < 2) continue;

        const u32 base = static_cast<u32>(vertices.size());
        for (const vec2& point : strokeRun) {
            MeshVertex vertex;
            vertex.setPosition(vec3(point.x, point.y, 0.0f));
            vertices.push_back(vertex);
        }
        for (u32 k = 0; k + 1u < static_cast<u32>(strokeRun.size()); ++k) {
            indices.push_back(base + k);
            indices.push_back(base + k + 1u);
        }
    }

    if (indices.empty()) return {};
    return FinishMesh(std::move(vertices), std::move(indices), name);
}

Mesh BuildLineSegmentsMesh(const vec2 from, const vec2 to, const std::string_view name) {
    return BuildSegmentsMesh(std::vector<vec2>{from, to}, false, name);
}

Mesh BuildPolylineSegmentsMesh(std::span<const vec2> points, const bool closed,
                               const std::string_view name) {
    return BuildSegmentsMesh(std::vector<vec2>(points.begin(), points.end()), closed, name);
}

Mesh BuildShapeMesh3d(const ShapeDescription& description) {
    switch (description.kind) {
        case ShapeKind3d::Rectangle:
            return BuildRectangleMesh(description.rectangle);
        case ShapeKind3d::Circle:
            return BuildCircleMesh(description.center, description.radius, description.segments);
        case ShapeKind3d::Ellipse:
            return BuildEllipseMesh(description.center, description.radiusX, description.radiusY,
                                    description.rotationDegrees, description.segments);
        case ShapeKind3d::Polygon: {
            std::vector<std::span<const vec2>> holes;
            holes.reserve(description.holes.size());
            for (const std::vector<vec2>& hole : description.holes) {
                holes.push_back(std::span<const vec2>(hole));
            }
            return BuildPolygonMesh(std::span<const vec2>(description.outline),
                                    std::span<const std::span<const vec2>>(holes));
        }
        case ShapeKind3d::Line: {
            if (description.outline.size() < 2) return {};
            // Duenne Linien brauchen kein Maschenband: sie bleiben ein Linienzug,
            // auch mit Strichmuster.
            if (description.style.width <= 1.0f) {
                if (description.style.dashed) {
                    return BuildDashedSegmentsMesh(description.outline, false, description.style,
                                                   "line segments");
                }
                return BuildLineSegmentsMesh(description.outline[0], description.outline[1]);
            }
            return BuildLineMesh(description.outline[0], description.outline[1], description.style);
        }
        case ShapeKind3d::Polyline:
            if (description.style.width <= 1.0f) {
                if (description.style.dashed) {
                    return BuildDashedSegmentsMesh(description.outline, description.closed,
                                                   description.style, "polyline segments");
                }
                return BuildPolylineSegmentsMesh(std::span<const vec2>(description.outline),
                                                 description.closed);
            }
            return BuildPolylineMesh(std::span<const vec2>(description.outline), description.style,
                                     description.closed);
        case ShapeKind3d::Spline:
            if (description.stroked) {
                if (description.style.width <= 1.0f) {
                    const std::vector<vec2> samples =
                        description.catmullRom
                            ? FlattenCatmullRomSamples(description.outline, description.segments)
                            : FlattenBezierSamples(description.outline, description.segments);
                    if (description.style.dashed) {
                        return BuildDashedSegmentsMesh(samples, false, description.style,
                                                       "spline segments");
                    }
                    return BuildPolylineSegmentsMesh(std::span<const vec2>(samples), false,
                                                     "spline segments");
                }
                return BuildSplineStrokeMesh(std::span<const vec2>(description.outline),
                                             description.style, description.catmullRom,
                                             description.segments);
            }
            return BuildSplineMesh(std::span<const vec2>(description.outline),
                                   description.style.width, description.catmullRom,
                                   description.segments);
        case ShapeKind3d::Tilemap:
            return BuildTilemapMesh(std::span<const ShapeTile>(description.tiles));
        case ShapeKind3d::Raster:
            return BuildRasterMesh(std::span<const Color>(description.pixels),
                                   description.rasterWidth, description.rasterHeight,
                                   description.rasterOrigin, description.rasterCellSize);
    }

    return {};
}

}  // namespace sgl
