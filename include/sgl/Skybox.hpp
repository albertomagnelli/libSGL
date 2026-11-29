#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Skybox
//
// Sechs Einzelbilder werden zu einer Cube-Map zusammengefasst und mit einem
// Vollbilddreieck gezeichnet. Der Fragment-Shader rechnet aus der
// Bildschirmposition einen Blickstrahl und liest die Cube-Map in dieser
// Richtung. Die Skybox liegt damit immer hinter der Szene (Tiefentest aus).
//
// Integration in Render3d:
//
//   Skybox skybox;
//   skybox.loadFromDirectory(SGL_SKY_RESOURCES "/sky");
//   settings.skybox = &skybox;
//
// hdrOutput() ist standardmaessig true: Die sRGB-Bilder werden beim Sampling
// nach linear gewandelt und von Render3d tonemappt. Mit hdrOutput(false)
// liefert draw() die Rohwerte fuer die direkte Ausgabe.
//
// Alle GL-Aufrufe brauchen einen aktiven Kontext (CreateWindow/InitWindow).
// ─────────────────────────────────────────────────────────────────────────────

#include <string>

#include "Image.hpp"
#include "Types.hpp"

namespace sgl {

class Skybox {
public:
    Skybox() = default;
    ~Skybox();

    Skybox(const Skybox&) = delete;
    Skybox& operator=(const Skybox&) = delete;
    Skybox(Skybox&& other) noexcept;
    Skybox& operator=(Skybox&& other) noexcept;

    // Sechs Dateien in der Reihenfolge rechts, links, oben, unten, vorne, hinten
    // (= +X, -X, +Y, -Y, +Z, -Z).
    bool loadFromFiles(const std::string& right, const std::string& left, const std::string& top,
                       const std::string& bottom, const std::string& front,
                       const std::string& back);

    // Verzeichnis mit sechs Bildern. Gesucht werden right/left/top/bottom/
    // front/back, px/nx/... und posx/negx/... (png/jpg/jpeg/tga).
    bool loadFromDirectory(const std::string& directory);

    void unload();
    [[nodiscard]] bool isValid() const;

    [[nodiscard]] u32 id() const { return m_texture; }
    [[nodiscard]] i32 size() const { return m_size; }
    [[nodiscard]] i32 faceCount() const { return m_loadedFaces; }

    void setBrightness(f32 brightness);
    [[nodiscard]] f32 brightness() const;

    void setHdrOutput(bool hdr);
    [[nodiscard]] bool hdrOutput() const;

    // inverseViewProjection = inverse(projection * view).
    void draw(const mat4& inverseViewProjection, const vec3& cameraPosition) const;

    static void SetSeamless(bool seamless);
    [[nodiscard]] static bool IsSeamless();

private:
    bool loadFace(i32 index, const std::string& path);
    bool finish();

    struct Uniforms {
        i32 inverseViewProjection{-1};
        i32 cameraPosition{-1};
        i32 brightness{-1};
        i32 hdrOutput{-1};
        i32 cubeMap{-1};
    };

    u32      m_texture{0};
    u32      m_vertexArray{0};
    u32      m_shader{0};
    Uniforms m_uniforms{};
    i32      m_size{0};
    i32 m_loadedFaces{0};
    f32 m_brightness{1.0f};
    bool m_hdrOutput{true};
};

} // namespace sgl
