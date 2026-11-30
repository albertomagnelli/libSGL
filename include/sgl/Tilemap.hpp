#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Tilemap
//
// Runtime für Tiled-Karten im TMJ- (JSON) oder TMX-Format (XML). Unterstützt:
//   * Tile-Layer mit CSV-/Array-Daten
//   * Tilesets inline oder als externe .tsj/.tsx-Datei
//   * Tile-Animationen
//   * Objekt-Layer
//   * Sichtbarkeit/Opacity/Offsets
//
// Das Tileset-Bild wird beim Laden als CPU-Image gelesen; die GPU-Textur wird
// beim ersten Zeichnen im aktiven OpenGL-Kontext erzeugt.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstddef>
#include <expected>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Color.hpp"
#include "Image.hpp"
#include "Texture.hpp"
#include "Types.hpp"

namespace sgl {

class TilemapError : public std::runtime_error {
public:
    explicit TilemapError(const std::string& message) : std::runtime_error(message) {}
};

struct TileAnimationFrame {
    u32 tileId{0};
    f32 duration{0.0f}; // Sekunden
};

struct TileAnimation {
    std::vector<TileAnimationFrame> frames;

    [[nodiscard]] f32 duration() const noexcept;
    [[nodiscard]] u32 tileAt(f32 timeSeconds) const noexcept;
};

struct Tileset {
    u32 firstGid{1};
    std::string name;
    i32 tileWidth{0};
    i32 tileHeight{0};
    i32 columns{0};
    i32 margin{0};
    i32 spacing{0};
    std::filesystem::path imagePath;
    Image image;
    std::unordered_map<u32, TileAnimation> animations;
    // Lokale Tile-ID -> Custom Properties (z. B. collider=true).
    std::unordered_map<u32, std::unordered_map<std::string, std::string>> tileProperties;

    [[nodiscard]] bool containsGid(u32 gid) const noexcept;
    [[nodiscard]] Rectangle sourceRect(u32 localId, f32 timeSeconds) const noexcept;
    // Erzeugt bei Bedarf die GPU-Textur. Benötigt einen aktiven GL-Kontext.
    [[nodiscard]] const Texture2d& getTexture() const;

private:
    mutable Texture2d m_texture;
};

struct TileLayer {
    std::string name;
    bool visible{true};
    f32 opacity{1.0f};
    f32 offsetX{0.0f};
    f32 offsetY{0.0f};
    i32 width{0};
    i32 height{0};
    std::vector<u32> gids;
};

struct TileObject {
    std::string name;
    std::string type;
    std::string layer;
    vec2 position{0.0f};
    vec2 size{0.0f};
    u32 gid{0};
    bool visible{true};
};

class Tilemap {
public:
    Tilemap() = default;

    [[nodiscard]] static std::expected<Tilemap, TilemapError>
    LoadFromFile(const std::filesystem::path& file);
    [[nodiscard]] static std::expected<Tilemap, TilemapError>
    LoadFromMemory(std::string_view text, const std::filesystem::path& sourcePath = {});

    [[nodiscard]] i32 getWidth() const noexcept { return m_width; }
    [[nodiscard]] i32 getHeight() const noexcept { return m_height; }
    [[nodiscard]] i32 getTileWidth() const noexcept { return m_tileWidth; }
    [[nodiscard]] i32 getTileHeight() const noexcept { return m_tileHeight; }
    [[nodiscard]] const std::vector<TileLayer>& getLayers() const noexcept { return m_layers; }
    [[nodiscard]] const std::vector<TileObject>& getObjects() const noexcept { return m_objects; }
    [[nodiscard]] const std::vector<Tileset>& getTilesets() const noexcept { return m_tilesets; }

    // Zeichnet alle sichtbaren Tile-Layer in den aktuell aktiven Batch2d.
    void draw(f32 timeSeconds, Color tint = WHITE) const;

private:
    i32 m_width{0};
    i32 m_height{0};
    i32 m_tileWidth{0};
    i32 m_tileHeight{0};
    std::vector<Tileset> m_tilesets;
    std::vector<TileLayer> m_layers;
    std::vector<TileObject> m_objects;

    friend class TilemapParser;
};

} // namespace sgl
