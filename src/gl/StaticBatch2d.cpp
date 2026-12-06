#include <sgl/StaticBatch2d.hpp>

#include <memory>
#include <utility>

#include <sgl/ShapeMeshes.hpp>
#include <sgl/Texture.hpp>

namespace sgl {

void StaticBatch2d::clear() {
    m_commands.clear();
    m_batch.clear();
    m_dirty = true;
}

void StaticBatch2d::addRectangle(const Rectangle rectangle, const Color color) {
    Command command;
    command.type      = Command::Type::Rectangle;
    command.rectangle = rectangle;
    command.color     = color;
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addRectangle(const f32 x, const f32 y, const f32 width, const f32 height,
                                 const Color color) {
    addRectangle(Rectangle{x, y, width, height}, color);
}

void StaticBatch2d::addRectangleLines(const Rectangle rectangle, const Color color,
                                      const f32 thickness) {
    LineStyle style;
    style.width = thickness;
    addRectangleLines(rectangle, color, style);
}

void StaticBatch2d::addRectangleLines(const Rectangle rectangle, const Color color,
                                      const LineStyle& style) {
    Command command;
    command.type      = Command::Type::RectangleLines;
    command.rectangle = rectangle;
    command.color     = color;
    command.style     = style;
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addRectangleRounded(const Rectangle rectangle, const f32 roundness,
                                        const Color color, const i32 segments) {
    Command command;
    command.type      = Command::Type::RectangleRounded;
    command.rectangle = rectangle;
    command.roundness = roundness;
    command.color     = color;
    command.segments  = segments;
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addRectangleRoundedLines(const Rectangle rectangle, const f32 roundness,
                                             const Color color, const f32 thickness,
                                             const i32 segments) {
    LineStyle style;
    style.width = thickness;
    addRectangleRoundedLines(rectangle, roundness, color, style, segments);
}

void StaticBatch2d::addRectangleRoundedLines(const Rectangle rectangle, const f32 roundness,
                                             const Color color, const LineStyle& style,
                                             const i32 segments) {
    Command command;
    command.type      = Command::Type::RectangleRoundedLines;
    command.rectangle = rectangle;
    command.roundness = roundness;
    command.color     = color;
    command.style     = style;
    command.segments  = segments;
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addCircle(const vec2 center, const f32 radius, const Color color) {
    Command command;
    command.type    = Command::Type::Circle;
    command.center  = center;
    command.radiusX = radius;
    command.color   = color;
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addCircleLines(const vec2 center, const f32 radius, const Color color,
                                   const f32 thickness) {
    LineStyle style;
    style.width = thickness;
    addCircleLines(center, radius, color, style);
}

void StaticBatch2d::addCircleLines(const vec2 center, const f32 radius, const Color color,
                                   const LineStyle& style) {
    Command command;
    command.type    = Command::Type::CircleLines;
    command.center  = center;
    command.radiusX = radius;
    command.color   = color;
    command.style   = style;
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addEllipse(const vec2 center, const f32 radiusX, const f32 radiusY,
                               const Color color) {
    Command command;
    command.type    = Command::Type::Ellipse;
    command.center  = center;
    command.radiusX = radiusX;
    command.radiusY = radiusY;
    command.color   = color;
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addEllipseLines(const vec2 center, const f32 radiusX, const f32 radiusY,
                                    const Color color, const f32 thickness) {
    LineStyle style;
    style.width = thickness;
    addEllipseLines(center, radiusX, radiusY, color, style);
}

void StaticBatch2d::addEllipseLines(const vec2 center, const f32 radiusX, const f32 radiusY,
                                    const Color color, const LineStyle& style) {
    Command command;
    command.type    = Command::Type::EllipseLines;
    command.center  = center;
    command.radiusX = radiusX;
    command.radiusY = radiusY;
    command.color   = color;
    command.style   = style;
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addTriangle(const vec2 a, const vec2 b, const vec2 c, const Color color) {
    Command command;
    command.type  = Command::Type::Triangle;
    command.a     = a;
    command.b     = b;
    command.c     = c;
    command.color = color;
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addPolygon(std::span<const vec2> points, const Color color) {
    Command command;
    command.type  = Command::Type::Polygon;
    command.color = color;
    command.points.assign(points.begin(), points.end());
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addLine(const vec2 from, const vec2 to, const Color color,
                            const f32 thickness) {
    LineStyle style;
    style.width = thickness;
    addLine(from, to, color, style);
}

void StaticBatch2d::addLine(const vec2 from, const vec2 to, const Color color,
                            const LineStyle& style) {
    Command command;
    command.type  = Command::Type::Line;
    command.a     = from;
    command.b     = to;
    command.color = color;
    command.style = style;
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addPolyline(std::span<const vec2> points, const Color color,
                                const f32 thickness) {
    LineStyle style;
    style.width = thickness;
    addPolyline(points, color, style);
}

void StaticBatch2d::addPolyline(std::span<const vec2> points, const Color color,
                                const LineStyle& style) {
    Command command;
    command.type      = Command::Type::Polyline;
    command.color     = color;
    command.style     = style;
    command.points.assign(points.begin(), points.end());
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addPolygonOutline(std::span<const vec2> points, const Color color,
                                      const f32 thickness) {
    LineStyle style;
    style.width = thickness;
    addPolygonOutline(points, color, style);
}

void StaticBatch2d::addPolygonOutline(std::span<const vec2> points, const Color color,
                                      const LineStyle& style) {
    Command command;
    command.type      = Command::Type::PolygonOutline;
    command.color     = color;
    command.style     = style;
    command.points.assign(points.begin(), points.end());
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addBezierSpline(std::span<const vec2> points, const Color color,
                                    const f32 thickness, const i32 segmentsPerCurve) {
    LineStyle style;
    style.width = thickness;
    addBezierSpline(points, color, style, segmentsPerCurve);
}

void StaticBatch2d::addBezierSpline(std::span<const vec2> points, const Color color,
                                    const LineStyle& style, const i32 segmentsPerCurve) {
    Command command;
    command.type     = Command::Type::BezierSpline;
    command.color    = color;
    command.style    = style;
    command.segments = segmentsPerCurve;
    command.points.assign(points.begin(), points.end());
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addCatmullRomSpline(std::span<const vec2> points, const Color color,
                                        const f32 thickness, const i32 segmentsPerCurve) {
    LineStyle style;
    style.width = thickness;
    addCatmullRomSpline(points, color, style, segmentsPerCurve);
}

void StaticBatch2d::addCatmullRomSpline(std::span<const vec2> points, const Color color,
                                        const LineStyle& style, const i32 segmentsPerCurve) {
    Command command;
    command.type     = Command::Type::CatmullRomSpline;
    command.color    = color;
    command.style    = style;
    command.segments = segmentsPerCurve;
    command.points.assign(points.begin(), points.end());
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addTile(const Texture2d& texture, const Rectangle destination,
                            const Rectangle source, const Color tint) {
    Command command;
    command.type      = Command::Type::Tile;
    command.texture   = &texture;
    command.rectangle = destination;
    command.source    = source;
    command.color     = tint;
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addTilemap(const Texture2d& texture, const vec2 origin, const vec2 tileSize,
                               const i32 columns, const i32 rows, std::span<const Tile> tiles) {
    if (columns <= 0 || rows <= 0) return;
    if (tileSize.x <= 0.0f || tileSize.y <= 0.0f) return;

    std::vector<ShapeTile> shapeTiles;
    shapeTiles.reserve(tiles.size());

    for (i32 row = 0; row < rows; ++row) {
        for (i32 column = 0; column < columns; ++column) {
            const std::size_t index =
                static_cast<std::size_t>(row) * static_cast<std::size_t>(columns) +
                static_cast<std::size_t>(column);
            if (index >= tiles.size()) break;

            const Tile& tile = tiles[index];
            if (tile.source.width <= 0.0f || tile.source.height <= 0.0f) continue;

            ShapeTile shapeTile;
            shapeTile.destination = Rectangle{origin.x + static_cast<f32>(column) * tileSize.x,
                                              origin.y + static_cast<f32>(row) * tileSize.y,
                                              tileSize.x, tileSize.y};
            const f32 textureWidth = static_cast<f32>(texture.getWidth());
            const f32 textureHeight = static_cast<f32>(texture.getHeight());
            if (textureWidth > 0.0f && textureHeight > 0.0f) {
                shapeTile.uvMin = vec2(tile.source.x / textureWidth, tile.source.y / textureHeight);
                shapeTile.uvMax = vec2((tile.source.x + tile.source.width) / textureWidth,
                                       (tile.source.y + tile.source.height) / textureHeight);
            }
            shapeTile.tint = tile.tint;
            shapeTiles.push_back(shapeTile);
        }
    }

    if (shapeTiles.empty()) return;

    Command command;
    command.type        = Command::Type::Tilemap;
    command.texture     = &texture;
    command.meshStorage = std::make_shared<Mesh>(BuildTilemapMesh(shapeTiles));
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addRaster(std::span<const Color> pixels, const i32 width, const i32 height,
                              const vec2 origin, const f32 cellSize) {
    if (width <= 0 || height <= 0) return;

    const std::size_t needed = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (pixels.size() < needed) return;

    const f32 size = cellSize > 0.0f ? cellSize : 1.0f;
    auto mesh = std::make_shared<Mesh>(
        BuildRasterMesh(pixels.first(needed), width, height, origin, size));
    if (mesh->getIndices().empty()) return;

    Command command;
    command.type        = Command::Type::Raster;
    command.meshStorage = std::move(mesh);
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addMesh(const Mesh& mesh, const Texture2d& texture, const Color tint,
                            const mat3& transform) {
    Command command;
    command.type      = Command::Type::Mesh;
    command.texture   = &texture;
    command.mesh      = &mesh;
    command.color     = tint;
    command.transform = transform;
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::replay() {
    BeginBatch2d(&m_batch);

    for (const Command& command : m_commands) {
        switch (command.type) {
            case Command::Type::Rectangle:
                DrawRectangle(command.rectangle, command.color);
                break;
            case Command::Type::RectangleLines:
                DrawRectangleLines(command.rectangle, command.color, command.style);
                break;
            case Command::Type::RectangleRounded:
                DrawRectangleRounded(command.rectangle, command.roundness, command.color,
                                     command.segments);
                break;
            case Command::Type::RectangleRoundedLines:
                DrawRectangleRoundedLines(command.rectangle, command.roundness, command.color,
                                          command.style, command.segments);
                break;
            case Command::Type::Circle:
                DrawCircle(command.center, command.radiusX, command.color);
                break;
            case Command::Type::CircleLines:
                DrawCircleLines(command.center, command.radiusX, command.color, command.style);
                break;
            case Command::Type::Ellipse:
                DrawEllipse(command.center, command.radiusX, command.radiusY, command.color);
                break;
            case Command::Type::EllipseLines:
                DrawEllipseLines(command.center, command.radiusX, command.radiusY, command.color,
                                 command.style);
                break;
            case Command::Type::Triangle:
                DrawTriangle(command.a, command.b, command.c, command.color);
                break;
            case Command::Type::Polygon:
                DrawPolygon(command.points, command.color);
                break;
            case Command::Type::Line:
                DrawLine(command.a, command.b, command.color, command.style);
                break;
            case Command::Type::Polyline:
                DrawPolyline(command.points, command.color, command.style);
                break;
            case Command::Type::PolygonOutline:
                DrawPolygonLines(command.points, command.color, command.style);
                break;
            case Command::Type::BezierSpline:
                DrawBezierSpline(command.points, command.color, command.style, command.segments);
                break;
            case Command::Type::CatmullRomSpline:
                DrawCatmullRomSpline(command.points, command.color, command.style,
                                     command.segments);
                break;
            case Command::Type::Mesh:
                DrawMesh2d(*command.mesh, *command.texture, command.transform, command.color);
                break;
            case Command::Type::Tile:
                DrawTexture(*command.texture, command.source, command.rectangle, vec2(0.0f), 0.0f,
                            command.color);
                break;
            case Command::Type::Tilemap:
                DrawMesh2d(*command.meshStorage, *command.texture, mat3(1.0f), WHITE);
                break;
            case Command::Type::Raster:
                DrawMesh2d(*command.meshStorage, mat3(1.0f), WHITE);
                break;
        }
    }

    EndBatch2d();
}

void StaticBatch2d::build() {
    if (!m_dirty) return;

    replay();
    m_dirty = false;
}

}  // namespace sgl
