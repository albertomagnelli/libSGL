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
//   sky.Create();
//   sky.SetTimeOfDay(17.5f);
//   ...
//   settings.skyDome = &sky;
//
// Der Himmel wird in das HDR-Ziel gezeichnet und von Render3d tonemappt.
// Dafür muss HdrOutput() true sein (Default); die interne Tonemap-Schleife
// wird dann übersprungen. Für die Nutzung ohne Render3d kann HdrOutput(false)
// gesetzt werden, dann liefert Draw() ein fertig tonemapptes LDR-Bild.
//
// Alle GL-Aufrufe brauchen einen aktiven Kontext (CreateWindow/InitWindow).
// ─────────────────────────────────────────────────────────────────────────────

#include "Types.hpp"

namespace sgl {

class SkyDome {
public:
    struct Config {
        f32  timeOfDay{10.0f};     // Stunden 0..24 (6 = Sonnenaufgang, 12 = Mittag, 18 = Untergang)
        f32  celestialTilt{0.82f}; // Steilheit der Sonnenbahn

        f32  cloudCoverage{0.45f}; // 0 = klar, 1 = zugezogen
        f32  cloudOpacity{0.85f};  // Gesamtsichtbarkeit der Wolkenschicht
        f32  cloudScale{1500.0f};  // Wolkengroesse in Welteinheiten
        vec2 cloudWind{0.35f, -0.22f}; // Zugrichtung und Geschwindigkeit
        i32  cloudSteps{22};       // Raymarching-Schritte durch die Schicht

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

    bool Create();
    bool Create(const Config& config);
    void Unload();
    [[nodiscard]] bool IsValid() const;

    void Update(f32 deltaTime);

    void SetTimeOfDay(f32 hours);
    [[nodiscard]] f32 TimeOfDay() const;

    void SetCloudCoverage(f32 coverage);
    [[nodiscard]] f32 CloudCoverage() const;

    void SetCloudOpacity(f32 opacity);
    [[nodiscard]] f32 CloudOpacity() const;

    void SetCloudWind(const vec2& wind);
    [[nodiscard]] vec2 CloudWind() const;

    void SetCloudSteps(i32 steps);
    [[nodiscard]] i32 CloudSteps() const;

    void SetStarsStrength(f32 strength);
    [[nodiscard]] f32 StarsStrength() const;

    void SetExposure(f32 exposure);
    [[nodiscard]] f32 Exposure() const;

    void SetCloudsVisible(bool visible);
    [[nodiscard]] bool CloudsVisible() const;

    void SetHdrOutput(bool hdr);
    [[nodiscard]] bool HdrOutput() const;

    [[nodiscard]] u32 NoiseTexture() const;
    [[nodiscard]] i32 NoiseSize() const;

    [[nodiscard]] vec3 SunDirection() const;
    [[nodiscard]] vec3 MoonDirection() const;

    // inverseViewProjection = inverse(projection * view).
    // Zeichnet in das aktuell gebundene Ziel; Tiefentest/-schreiben bleiben aus.
    void Draw(const mat4& inverseViewProjection, const vec3& cameraPosition) const;

private:
    Config m_config{};
    f32    m_animationTime{0.0f};
    f32    m_starAngle{0.0f};

    u32 m_program{0};
    u32 m_vertexArray{0};
    u32 m_noiseTexture{0};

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

}  // namespace sgl
