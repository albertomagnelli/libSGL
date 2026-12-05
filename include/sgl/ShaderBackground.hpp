#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · ShaderBackground
//
// Vollbild-Hintergrund aus einem frei definierten Fragment-Shader. Der
// Vertex-Shader wird – wie bei Post-Processing-Programmen – automatisch als
// Vollbild-Dreieck erzeugt (siehe sgl::Shader). Der Nutzer schreibt nur die
// Fragment-Stufe:
//
//   in vec2 vUv;                 // 0..1, Ursprung unten links
//   out vec4 fragColor;
//
//   uniform vec2  uResolution;   // Zielgroesse in Pixeln
//   uniform float uTime;         // Sekunden
//   uniform int   uFrame;        // Framezaehler
//   uniform float uHdrOutput;    // 1 = lineare HDR-Ausgabe, 0 = fertige LDR-Farben
//
//   void main() {
//       fragColor = vec4(vUv, 0.5 + 0.5 * sin(uTime), 1.0);
//   }
//
// Einfache Nutzung ohne Render3d:
//
//   sgl::ShaderBackground background;
//   background.createFromSource(fragmentSource);
//   background.setHdrOutput(false);      // direkte Ausgabe ins Fenster
//   background.draw(width, height);      // time = GetTime(), interner Framezaehler
//
// Integration in Render3d:
//
//   sgl::ShaderBackground background;
//   background.createFromFile("assets/background.frag");
//
//   sgl::Render3dSettings settings;
//   settings.shaderBackground = &background;   // Ausgabe gilt als lineares HDR
//   sgl::BeginRender3d(&batch, settings);
//   sgl::EndRender3d();
//
// Integration in FrameGraph:
//
//   graph.setShaderBackground(&background);
//
// Eigene Uniforms setzt man vor dem Zeichnen über background.shader():
//
//   background.shader().setUniform("uTint", vec3(0.2f, 0.6f, 1.0f));
//
// Alle GL-Aufrufe brauchen einen aktiven Kontext (CreateWindow/InitWindow).
// ─────────────────────────────────────────────────────────────────────────────

#include <filesystem>
#include <string>
#include <string_view>

#include "Shader.hpp"
#include "Types.hpp"

namespace sgl {

class ShaderBackground {
public:
    ShaderBackground() = default;
    ~ShaderBackground();

    ShaderBackground(const ShaderBackground&) = delete;
    ShaderBackground& operator=(const ShaderBackground&) = delete;
    ShaderBackground(ShaderBackground&& other) noexcept;
    ShaderBackground& operator=(ShaderBackground&& other) noexcept;

    // Erzeugt das Programm aus einer reinen Fragment-Stufe. Schlägt der Aufbau
    // fehl, bleibt eine bereits vorhandene Fassung unverändert und isValid()
    // liefert weiterhin den alten Zustand. getLastError() beschreibt den Fehler.
    bool createFromSource(std::string_view fragmentSource, ShaderSourceOptions options = {});
    bool createFromFile(const std::filesystem::path& file, ShaderSourceOptions options = {});

    // Lädt die Fragment-Stufe erneut (Hot-Reload). Bei einem Fehler bleibt das
    // bisherige Programm aktiv.
    [[nodiscard]] bool reload();

    void unload();
    [[nodiscard]] bool isValid() const noexcept { return m_shader.isValid() && m_vertexArray != 0; }

    [[nodiscard]] const std::string& getLastError() const noexcept { return m_lastError; }

    // true (Default): Der Shader liefert lineare HDR-Farben für Render3d und
    // PostProcessing. false: Der Shader liefert fertige LDR-/sRGB-Farben für
    // die direkte Ausgabe. Der Wert wird als uHdrOutput an den Shader übergeben.
    void setHdrOutput(bool enabled) noexcept { m_hdrOutput = enabled; }
    [[nodiscard]] bool isHdrOutput() const noexcept { return m_hdrOutput; }

    // Zeichnet in das aktuell gebundene Framebuffer und den aktuellen Viewport.
    // Die erste Variante nutzt GetTime() und einen internen Framezähler, die
    // zweite erlaubt eine explizite Zeit-/Frameangabe (z. B. für Pause oder
    // deterministische Tests).
    void draw(i32 width, i32 height) const;
    void draw(i32 width, i32 height, f32 time, u32 frame) const;
    void draw(const ivec2& size) const;
    void draw(const ivec2& size, f32 time, u32 frame) const;

    // Direkter Zugriff auf das Programm für eigene Uniforms/Texturen.
    [[nodiscard]] Shader& shader() noexcept { return m_shader; }
    [[nodiscard]] const Shader& shader() const noexcept { return m_shader; }

private:
    static bool hasCurrentContext();
    bool ensureVertexArray();
    void drawImpl(i32 width, i32 height, f32 time, u32 frame) const;

    Shader m_shader{};
    u32 m_vertexArray{0};
    bool m_hdrOutput{true};
    mutable u32 m_frameCounter{0};
    std::string m_lastError{};
};

}  // namespace sgl
