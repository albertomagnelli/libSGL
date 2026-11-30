#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Render-Components
//
// Reine Datenkomponenten, die das RenderSystem in Batches uebersetzt. Sie
// halten keine GL-Objekte direkt, sondern teilen Texturen/Meshes/Materialien
// ueber shared_ptr (RAII bleibt in den Ressourcenklassen).
// ─────────────────────────────────────────────────────────────────────────────

#include <memory>
#include <string>

#include "sgl/Camera2d.hpp"
#include "sgl/Camera3d.hpp"
#include "sgl/Color.hpp"
#include "sgl/Geometry.hpp"
#include "sgl/Material.hpp"
#include "sgl/Model.hpp"
#include "sgl/Render3d.hpp"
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

}  // namespace sgl::engine
