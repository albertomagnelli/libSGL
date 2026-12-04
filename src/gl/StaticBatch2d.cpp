#include <sgl/StaticBatch2d.hpp>

#include <utility>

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

void StaticBatch2d::addCircle(const vec2 center, const f32 radius, const Color color) {
    Command command;
    command.type    = Command::Type::Circle;
    command.center  = center;
    command.radiusX = radius;
    command.color   = color;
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

    Command command;
    command.type     = Command::Type::Tilemap;
    command.texture  = &texture;
    command.origin   = origin;
    command.tileSize = tileSize;
    command.columns  = columns;
    command.rows     = rows;
    command.tiles.assign(tiles.begin(), tiles.end());
    m_commands.push_back(std::move(command));
    m_dirty = true;
}

void StaticBatch2d::addRaster(std::span<const Color> pixels, const i32 width, const i32 height,
                              const vec2 origin, const f32 cellSize) {
    if (width <= 0 || height <= 0) return;

    const std::size_t needed = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (pixels.size() < needed) return;

    Command command;
    command.type     = Command::Type::Raster;
    command.origin   = origin;
    command.cellSize = cellSize > 0.0f ? cellSize : 1.0f;
    command.columns  = width;
    command.rows     = height;
    command.pixels.assign(pixels.begin(), pixels.begin() + needed);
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
            case Command::Type::Circle:
                DrawCircle(command.center, command.radiusX, command.color);
                break;
            case Command::Type::Ellipse:
                DrawEllipse(command.center, command.radiusX, command.radiusY, command.color);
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
            case Command::Type::Tile:
                DrawTexture(*command.texture, command.source, command.rectangle, vec2(0.0f), 0.0f,
                            command.color);
                break;
            case Command::Type::Tilemap: {
                for (i32 row = 0; row < command.rows; ++row) {
                    for (i32 column = 0; column < command.columns; ++column) {
                        const std::size_t index = static_cast<std::size_t>(row) * command.columns +
                                                  static_cast<std::size_t>(column);
                        if (index >= command.tiles.size()) break;

                        const Tile& tile = command.tiles[index];
                        if (tile.source.width <= 0.0f || tile.source.height <= 0.0f) continue;

                        const Rectangle destination{
                            command.origin.x + static_cast<f32>(column) * command.tileSize.x,
                            command.origin.y + static_cast<f32>(row) * command.tileSize.y,
                            command.tileSize.x, command.tileSize.y};
                        DrawTexture(*command.texture, tile.source, destination, vec2(0.0f), 0.0f,
                                    tile.tint);
                    }
                }
                break;
            }
            case Command::Type::Raster: {
                // Identische Farben einer Zeile werden zu einem Rechteck zusammengefasst.
                for (i32 row = 0; row < command.rows; ++row) {
                    i32 runStart = -1;
                    Color runColor{};

                    for (i32 column = 0; column <= command.columns; ++column) {
                        const bool end = column == command.columns;
                        const Color color = end
                            ? Color{}
                            : command.pixels[static_cast<std::size_t>(row) * command.columns +
                                             static_cast<std::size_t>(column)];
                        const bool draw = !end && color.a != 0;

                        if (draw && runStart >= 0 && color == runColor) continue;

                        if (runStart >= 0) {
                            DrawRectangle(Rectangle{
                                command.origin.x + static_cast<f32>(runStart) * command.cellSize,
                                command.origin.y + static_cast<f32>(row) * command.cellSize,
                                static_cast<f32>(column - runStart) * command.cellSize,
                                command.cellSize}, runColor);
                        }

                        runStart = draw ? column : -1;
                        runColor = color;
                    }
                }
                break;
            }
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
