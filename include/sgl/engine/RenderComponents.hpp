#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Render-Components
//
// Reine Datenkomponenten, die das RenderSystem in Batches uebersetzt. Sie
// halten keine GL-Objekte direkt, sondern teilen Texturen/Meshes/Materialien
// ueber shared_ptr (RAII bleibt in den Ressourcenklassen).
// ─────────────────────────────────────────────────────────────────────────────

#include <memory>
#include <span>
#include <string>
#include <vector>

#include "sgl/Camera2d.hpp"
#include "sgl/Camera3d.hpp"
#include "sgl/Color.hpp"
#include "sgl/Geometry.hpp"
#include "sgl/Material.hpp"
#include "sgl/Model.hpp"
#include "sgl/Render3d.hpp"
#include "sgl/ShapeMeshes.hpp"
#include "sgl/TextLayout.hpp"
#include "sgl/Texture.hpp"
#include "sgl/Types.hpp"

namespace sgl::engine {

struct SpriteRenderer {
    std::shared_ptr<Texture2d> texture;
    Color tint{WHITE};
    Rectangle source{};        // width/height 0 = gesamte Textur
    bool visible{true};
    i32  sortingOrder{0};
    std::string texturePath;   // optional, fuer Serialisierung

    // Bequemer Weg: erzeugt eine GPU-Textur aus einem CPU-Bild.
    // Benoetigt einen aktiven OpenGL-Kontext.
    static SpriteRenderer fromImage(const Image& image, Color tint = WHITE) {
        SpriteRenderer sprite;
        sprite.texture = std::make_shared<Texture2d>(Texture2d::FromImage(image));
        sprite.tint = tint;
        return sprite;
    }
};

struct MeshRenderer {
    std::shared_ptr<Mesh> mesh;
    std::shared_ptr<Material> material;
    bool castShadow{true};
    bool visible{true};
    std::string meshPath;      // optional, fuer Serialisierung
    std::string materialPath;  // optional, fuer Serialisierung
};

// Einheitsprimitive ohne eigenes Mesh-Asset. Das Mesh kommt aus dem
// Primitive-Cache von Render3d und ist pro Typ/Segmentzahl stabil.
struct PrimitiveRenderer {
    PrimitiveKind3d       kind{PrimitiveKind3d::Cube};
    u32                   arg0{0};  // Segmente
    u32                   arg1{0};  // Ringe bzw. zweite Segmentzahl
    std::shared_ptr<Material> material;
    bool                  visible{true};
};

// Statische 2D-Form als 3D-Mesh in der Ebene z = 0. Die Komponente beschreibt nur
// die Form; das Mesh baut der ExtractSystem ueber seinen Form-Mesh-Cache, und der
// Geometrie-Pool haelt es persistent auf der GPU.
struct ShapeRenderer {
    ShapeDescription shape{};
    std::shared_ptr<Material> material;
    bool             visible{true};

    static ShapeRenderer rectangle(Rectangle rectangle, std::shared_ptr<Material> material = nullptr) {
        ShapeRenderer renderer;
        renderer.shape.kind = ShapeKind3d::Rectangle;
        renderer.shape.rectangle = rectangle;
        renderer.material = std::move(material);
        return renderer;
    }

    static ShapeRenderer circle(vec2 center, f32 radius, i32 segments = 32,
                                std::shared_ptr<Material> material = nullptr) {
        ShapeRenderer renderer;
        renderer.shape.kind = ShapeKind3d::Circle;
        renderer.shape.center = center;
        renderer.shape.radius = radius;
        renderer.shape.segments = segments;
        renderer.material = std::move(material);
        return renderer;
    }

    static ShapeRenderer ellipse(vec2 center, f32 radiusX, f32 radiusY, f32 rotationDegrees = 0.0f,
                                 i32 segments = 32, std::shared_ptr<Material> material = nullptr) {
        ShapeRenderer renderer;
        renderer.shape.kind = ShapeKind3d::Ellipse;
        renderer.shape.center = center;
        renderer.shape.radiusX = radiusX;
        renderer.shape.radiusY = radiusY;
        renderer.shape.rotationDegrees = rotationDegrees;
        renderer.shape.segments = segments;
        renderer.material = std::move(material);
        return renderer;
    }

    static ShapeRenderer polygon(std::vector<vec2> outline, std::vector<std::vector<vec2>> holes = {},
                                 std::shared_ptr<Material> material = nullptr) {
        ShapeRenderer renderer;
        renderer.shape.kind = ShapeKind3d::Polygon;
        renderer.shape.outline = std::move(outline);
        renderer.shape.holes = std::move(holes);
        renderer.material = std::move(material);
        return renderer;
    }

    static ShapeRenderer spline(std::vector<vec2> points, f32 thickness = 1.0f,
                                bool catmullRom = false, i32 segments = 32,
                                std::shared_ptr<Material> material = nullptr) {
        ShapeRenderer renderer;
        renderer.shape.kind = ShapeKind3d::Spline;
        renderer.shape.outline = std::move(points);
        renderer.shape.style.width = thickness;
        renderer.shape.catmullRom = catmullRom;
        renderer.shape.segments = segments;
        renderer.material = std::move(material);
        return renderer;
    }

    // Spline als Linienzug mit Cap, Join und Strichmuster statt als Band.
    static ShapeRenderer splineStroke(std::vector<vec2> points, LineStyle style = {},
                                      bool catmullRom = false, i32 segments = 32,
                                      std::shared_ptr<Material> material = nullptr) {
        ShapeRenderer renderer;
        renderer.shape.kind = ShapeKind3d::Spline;
        renderer.shape.stroked = true;
        renderer.shape.outline = std::move(points);
        renderer.shape.style = style;
        renderer.shape.catmullRom = catmullRom;
        renderer.shape.segments = segments;
        renderer.material = std::move(material);
        return renderer;
    }

    // Statische Linie: Level-Umriss, Strasse, Gizmo. Die Breite ist die Breite
    // der Masche in 2D-Einheiten, Cap und Join wirken wie im 2D-Renderer.
    static ShapeRenderer line(vec2 from, vec2 to, LineStyle style = {},
                              std::shared_ptr<Material> material = nullptr) {
        ShapeRenderer renderer;
        renderer.shape.kind = ShapeKind3d::Line;
        renderer.shape.outline = {from, to};
        renderer.shape.style = style;
        renderer.material = std::move(material);
        return renderer;
    }

    static ShapeRenderer polyline(std::vector<vec2> points, LineStyle style = {},
                                  bool closed = false, std::shared_ptr<Material> material = nullptr) {
        ShapeRenderer renderer;
        renderer.shape.kind = ShapeKind3d::Polyline;
        renderer.shape.outline = std::move(points);
        renderer.shape.style = style;
        renderer.shape.closed = closed;
        renderer.material = std::move(material);
        return renderer;
    }

    // Statische Kachelebene: eine Ebene ist ein Mesh mit eigenen UVs pro Kachel.
    // Die Albedo-Textur kommt aus dem Material (`Material::setAlbedoMap`), die
    // Ebene selbst ist eine persistente Pool-Range und wird ueber Instanzen
    // vervielfaeltigt. `MakeShapeTiles()` uebersetzt einen Kachelplan in Kacheln.
    static ShapeRenderer tilemap(std::vector<ShapeTile> tiles,
                                 std::shared_ptr<Material> material = nullptr) {
        ShapeRenderer renderer;
        renderer.shape.kind = ShapeKind3d::Tilemap;
        renderer.shape.tiles = std::move(tiles);
        renderer.material = std::move(material);
        return renderer;
    }

    // Farb-Raster als persistentes Mesh mit Vertex-Farben. `pixels` ist row-major
    // (width * height); transparente Pixel entfallen, gleiche Farben einer Zeile
    // werden zusammengefasst. Das Mesh braucht keine Textur.
    static ShapeRenderer raster(std::span<const Color> pixels, i32 width, i32 height,
                                vec2 origin = vec2(0.0f), f32 cellSize = 1.0f,
                                std::shared_ptr<Material> material = nullptr) {
        ShapeRenderer renderer;
        renderer.shape.kind = ShapeKind3d::Raster;
        renderer.shape.rasterWidth = width;
        renderer.shape.rasterHeight = height;
        renderer.shape.rasterOrigin = origin;
        renderer.shape.rasterCellSize = cellSize;
        renderer.shape.pixels.assign(pixels.begin(), pixels.end());
        renderer.material = std::move(material);
        return renderer;
    }
};

struct Camera {
    Camera3d camera3d{};
    Camera2d camera2d{};
    bool is3d{true};
    bool primary{true};
    // 2D: true = Weltkoordinaten sind Fensterpixel (Identity-View).
    // false = Camera2d::viewMatrix wird verwendet.
    bool pixelSpace{true};
};

struct Light {
    Light3d data{};
};

struct Text2d {
    std::string text;
    f32         size{16.0f};
    Color       color{WHITE};
    TextLayoutOptions options{};
    bool        visible{true};
    i32         sortingOrder{0};
};

// Statischer 3D-Text. Die Font- und Material-Ressourcen werden per shared_ptr
// geteilt; das eigentliche Text-Mesh haelt das RenderSystem in einem CPU-Cache.
struct Text3d {
    std::shared_ptr<Font3d> font;
    std::string             text;
    f32                     size{1.0f};
    f32                     depth{0.2f};
    MeshQuality             quality{MeshQuality::Normal};
    std::shared_ptr<Material> material;
    bool                    visible{true};
};

// Lebensdauer-Marker fuer die spaetere Extraktion in persistente GPU-Instanzen.
// Sie enthalten keine GL-Handles und koennen gefahrlos in flecs-Archetypen
// verschoben werden.
struct StaticRender {};
struct DynamicRender {};
struct RenderDirty {};

}  // namespace sgl::engine
