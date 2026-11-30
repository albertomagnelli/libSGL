#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · SkyDome
//
// Himmel als Vollbild-Shader (keine Geometrie):
//   * Atmosphaere mit Horizontdunst und Daemmerungsfaerbung
//   * Sonne und Mond mit Scheibe und Hof
//   * Sternenfeld, das um den Himmelspol dreht
//   * volumetrische Wolken (Raymarching durch eine 3D-Noise-Schicht)
//
// Das Wolkenvolumen wird beim Anlegen mit einem Compute-Shader erzeugt
// (kachelbares fBm plus Worley-Zellen) und als 3D-Textur gehalten.
//
// Integration in Render3d:
//
//   SkyDome sky;
//   sky.create();
//   sky.setTimeOfDay(17.5f);
//   ...
//   settings.skyDome = &sky;
//
// Der Himmel wird in das HDR-Ziel gezeichnet und von Render3d tonemappt.
// Dafür muss hdrOutput() true sein (Default); die interne Tonemap-Schleife
// wird dann übersprungen. Für die Nutzung ohne Render3d kann hdrOutput(false)
// gesetzt werden, dann liefert draw() ein fertig tonemapptes LDR-Bild.
//
// Alle GL-Aufrufe brauchen einen aktiven Kontext (CreateWindow/InitWindow).
// ─────────────────────────────────────────────────────────────────────────────

#include "Types.hpp"

namespace sgl {

class SkyDome {
public:
    struct Config {
        f32 timeOfDay{10.0f};     // Stunden 0..24 (6 = Sonnenaufgang, 12 = Mittag, 18 = Untergang)
        f32 celestialTilt{0.82f}; // Steilheit der Sonnenbahn

        f32 cloudCoverage{0.45f};      // 0 = klar, 1 = zugezogen
        f32 cloudOpacity{0.85f};       // Gesamtsichtbarkeit der Wolkenschicht
        f32 cloudScale{1500.0f};       // Wolkengroesse in Welteinheiten
        vec2 cloudWind{0.35f, -0.22f}; // Zugrichtung und Geschwindigkeit
        i32 cloudSteps{22};            // Raymarching-Schritte durch die Schicht
        // Aufloesung des Himmels relativ zum Ziel (0.25..1.0). Werte < 1
        // rendern in ein kleineres Zwischenziel und skalieren hoch; das spart
        // bei den volumetrischen Wolken viel Fragmentarbeit.
        f32 renderScale{1.0f};

        bool clouds{true};
        bool stars{true};
        bool sun{true};
        bool moon{true};

        f32 starsStrength{1.0f};
        f32 exposure{1.0f};

        // true: lineare HDR-Ausgabe fuer Render3d, false: intern tonemapptes LDR
        bool hdrOutput{true};

        i32 noiseSize{64}; // Aufloesung des Wolkenvolumens (16..128)
    };

    SkyDome() = default;
    ~SkyDome();

    SkyDome(const SkyDome&) = delete;
    SkyDome& operator=(const SkyDome&) = delete;
    SkyDome(SkyDome&& other) noexcept;
    SkyDome& operator=(SkyDome&& other) noexcept;

    bool create();
    bool create(const Config& config);
    void unload();
    [[nodiscard]] bool isValid() const;

    void update(f32 deltaTime);

    void setTimeOfDay(f32 hours);
    [[nodiscard]] f32 timeOfDay() const;

    void setCloudCoverage(f32 coverage);
    [[nodiscard]] f32 cloudCoverage() const;

    void setCloudOpacity(f32 opacity);
    [[nodiscard]] f32 cloudOpacity() const;

    void setCloudWind(const vec2& wind);
    [[nodiscard]] vec2 cloudWind() const;

    void setCloudSteps(i32 steps);
    [[nodiscard]] i32 cloudSteps() const;

    void setRenderScale(f32 scale);
    [[nodiscard]] f32 renderScale() const;

    void setStarsStrength(f32 strength);
    [[nodiscard]] f32 starsStrength() const;

    void setExposure(f32 exposure);
    [[nodiscard]] f32 exposure() const;

    void setCloudsVisible(bool visible);
    [[nodiscard]] bool cloudsVisible() const;

    void setHdrOutput(bool hdr);
    [[nodiscard]] bool hdrOutput() const;

    [[nodiscard]] u32 noiseTexture() const;
    [[nodiscard]] i32 noiseSize() const;

    [[nodiscard]] vec3 sunDirection() const;
    [[nodiscard]] vec3 moonDirection() const;

    // inverseViewProjection = inverse(projection * view).
    // Zeichnet in das aktuell gebundene Ziel; Tiefentest/-schreiben bleiben aus.
    void draw(const mat4& inverseViewProjection, const vec3& cameraPosition) const;

private:
    Config m_config{};
    f32 m_animationTime{0.0f};
    f32 m_starAngle{0.0f};

    u32 m_program{0};
    u32 m_vertexArray{0};
    u32 m_noiseTexture{0};
    u32 m_copyProgram{0};
    i32 m_copySource{-1};

    // Zwischenziel fuer renderScale < 1. draw() ist const, deshalb mutable.
    mutable u32 m_scaledFramebuffer{0};
    mutable u32 m_scaledColor{0};
    mutable i32 m_scaledWidth{0};
    mutable i32 m_scaledHeight{0};
    mutable bool m_scaledHdr{false};

    struct Uniforms {
        i32 inverseViewProjection{-1};
        i32 cameraPosition{-1};
        i32 sunDirection{-1};
        i32 moonDirection{-1};
        i32 time{-1};
        i32 starAngle{-1};
        i32 cloudNoise{-1};
        i32 cloudCoverage{-1};
        i32 cloudOpacity{-1};
        i32 cloudScale{-1};
        i32 cloudWind{-1};
        i32 cloudSteps{-1};
        i32 starsStrength{-1};
        i32 sunStrength{-1};
        i32 moonStrength{-1};
        i32 exposure{-1};
        i32 hdrOutput{-1};
    } m_uniforms{};

    vec3 m_sunDirection{0.0f, 1.0f, 0.0f};
    vec3 m_moonDirection{0.0f, -1.0f, 0.0f};
};

} // namespace sgl
