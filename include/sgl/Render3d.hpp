#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · Render3d
//
// Gebatchtes 3D-Rendering mit Frustumculling, Shadow-Mapping, Forward-/
// Deferred-Pfad, Flat-/Phong-/PBR-Shading und prozeduralen Primitiven.
//
//   Batch3d batch;
//   Render3d renderer(&batch);
//
//   BeginBatch3d(&batch);
//   DrawMesh(mesh, modelMatrix);
//   DrawSphere(translate(mat4(1.0f), vec3(0, 1, 0)), ORANGE);
//   EndBatch3d();
//
//   Render3dSettings settings;
//   settings.camera.position = {0, 3, 8};
//   BeginRender3d(&batch, settings);
//   EndRender3d();
//
// Mehrere Batches in einem Frame (gemeinsame Tiefe, Schatten und Lichter):
//
//   BeginFrame3d(settings);
//   SubmitBatch3d(batchA);
//   SubmitBatch3d(batchB);
//   EndFrame3d();
//
// Die GPU-Ressourcen (Mesh-/Material-Cache, Geometry-Pool, Shadow-Maps) gelten
// pro OpenGL-Kontext. Meshes und Materialien müssen bis EndRender3d() bzw.
// EndFrame3d() am Leben bleiben und dürfen währenddessen nicht verändert werden.
// ─────────────────────────────────────────────────────────────────────────────

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "Camera3d.hpp"
#include "Color.hpp"
#include "Framebuffer.hpp"
#include "MeshFont.hpp"
#include "Model.hpp"
#include "PostProcess.hpp"
#include "Types.hpp"

namespace sgl {

class Mesh;
class Material;
class SkyDome;
class Skybox;

namespace detail {
struct Batch3dAccess;
}

// ─── Beleuchtung ────────────────────────────────────────────────────────────

enum class LightType : u8 { Directional, Point, Spot };

struct Light3d {
    LightType type{LightType::Point};
    vec3      position{0.0f};
    vec3      direction{0.0f, -1.0f, 0.0f};
    vec3      color{1.0f};
    f32       intensity{1.0f};
    f32       range{10.0f};
    f32       innerConeDegrees{20.0f};
    f32       outerConeDegrees{30.0f};
    // Punkt-/Spotlichter duerfen eine Cube-Shadow-Map bekommen.
    bool      castsShadow{true};
};

// Maximale Anzahl gleichzeitig schattenwerfender Punkt-/Spotlichter.
inline constexpr u32 kMaxPointShadowLights = 8;

struct DirectionalLight {
    vec3 direction{-0.4f, -1.0f, -0.3f};
    vec3 color{1.0f};
    f32  intensity{1.0f};
};

// ─── Einstellungen ──────────────────────────────────────────────────────────

enum class ShadingModel : u8 { Flat, Phong, Pbr };
enum class RenderPath : u8 { Forward, Deferred };
enum class ShadowMode : u8 { None, Simple, Cascaded };

inline constexpr u32 kMaxShadowCascades = 4;

struct ShadowSettings {
    ShadowMode         mode{ShadowMode::Simple};
    u32                simpleResolution{2048};
    // Alle Kaskaden nutzen dieselbe Aufloesung wie die Simple-Map. So ist der
    // Qualitaetsunterschied zwischen Simple und Cascaded unabhaengig von der
    // Texturaufloesung und zeigt nur den Effekt der kleineren Kaskaden-Frusten.
    std::array<u32, kMaxShadowCascades> cascadeResolutions{2048, 2048, 2048, 2048};
    // Obergrenze fuer die Schatten-Zeichenweite. Der genutzte Frustum wird
    // pro Frame auf die sichtbare Geometrie gefittet und ist meist kleiner.
    f32                maxDistance{100.0f};
    f32                splitLambda{0.5f};
    // Konstanter Tiefen-Bias entlang der Lichtrichtung in Welt-Einheiten.
    // Intern wird er pro Kaskade in den normierten Tiefenbereich der
    // Shadow-Map umgerechnet, damit die Qualitaet unabhaengig von der
    // Groesse des gefitteten Frustums bleibt.
    f32                depthBias{0.05f};
    f32                normalBias{0.05f};
    // 1 = voller Schatten, 0 = Schatten komplett ausgeblendet.
    f32                strength{1.0f};
    bool               pcf{true};
    u32                pcfKernel{3};
};

// Cube-Schatten fuer Punkt- und Spotlichter. Die Karte wird pro Licht als
// Wuerfel mit sechs 90-Grad-Flaechen gerendert; die Tiefe ist linear
// (Distanz / Reichweite).
struct PointShadowSettings {
    bool enabled{false};
    u32  resolution{512};
    u32  pcfKernel{3};       // 1 = ein Tap, 3 = 3x3
    f32  depthBias{0.002f};
    f32  normalBias{0.03f};
    // 1 = voller Schatten, 0 = Punktlicht-Schatten komplett ausgeblendet.
    f32  strength{1.0f};
};

struct Render3dSettings {
    Camera3d camera;

    // Optional: explizite Matrizen statt Camera3d.
    bool useExplicitMatrices{false};
    mat4 view{1.0f};
    mat4 projection{1.0f};

    DirectionalLight         shadowLight;
    std::array<Light3d, 16>  lights{};
    u32                      lightCount{0};

    ShadingModel shading{ShadingModel::Phong};
    RenderPath   path{RenderPath::Forward};
    ShadowSettings shadows;
    PointShadowSettings pointShadows;

    // Optionaler Himmel. Wird in das HDR-Ziel gezeichnet, bevor die Szene
    // laeuft; Render3d tonemappt ihn zusammen mit der Szene.
    const SkyDome* skyDome{nullptr};
    const Skybox*  skybox{nullptr};
    bool         frustumCulling{true};
    bool         gpuCulling{true};
    // Ab dieser Instanzzahl GPU-Culling nutzen; 0 = immer (wenn aktiviert).
    u32          gpuCullingThreshold{1000};
    bool         bindlessTextures{true};
    // GPU-Zeitmessung über GL_TIME_ELAPSED. Ohne Query-Unterstützung ein No-Op.
    bool         gpuTiming{true};
    // Multisample-Antialiasing für Forward und Deferred. One = aus.
    SampleCount  msaaSamples{SampleCount::One};
    f32          exposure{1.0f};
    Color        clearColor{20, 24, 32, 255};
    bool         clearDepthAfter{true};

    // Optionale Post-Processing-Kette statt des eingebauten Tonemaps.
    bool                usePostProcess{false};
    PostProcessSettings postProcess{};
};

struct Render3dStats {
    u64          instances{0};
    u64          visible{0};
    u64          culled{0};
    u64          drawCalls{0};
    u64          vertices{0};
    u64          triangles{0};
    u64          batches{0};
    u32          textureSwitches{0};
    u32          stateChanges{0};
    f32          gpuTimeMs{0.0f};
    u32          lights{0};
    u32          shadowCascades{0};
    u32          pointShadows{0};
    u32          samples{1};
    RenderPath   path{RenderPath::Forward};
    ShadingModel shading{ShadingModel::Phong};
    bool         gpuCulling{false};
    bool         bindless{false};
};

// ─── Batch ──────────────────────────────────────────────────────────────────

class Batch3d {
public:
    Batch3d() = default;
    ~Batch3d();

    Batch3d(const Batch3d&) = delete;
    Batch3d& operator=(const Batch3d&) = delete;
    Batch3d(Batch3d&&) noexcept = default;
    Batch3d& operator=(Batch3d&&) noexcept = default;

    void clear();

    [[nodiscard]] bool isEmpty() const noexcept { return m_instances.empty(); }
    [[nodiscard]] std::size_t getInstanceCount() const noexcept { return m_instances.size(); }

    struct MaterialOverride {
        Color albedo{255, 255, 255, 255};
        Color emissive{0, 0, 0, 255};
        f32   metallic{0.0f};
        f32   roughness{0.6f};
        bool  active{false};
    };

    struct Instance {
        const Mesh*      mesh{nullptr};
        mat4             transform{1.0f};
        const Material*  material{nullptr};
        MaterialOverride overrideMaterial{};
    };

private:
    friend struct detail::Batch3dAccess;

    std::vector<Instance>     m_instances;
    std::vector<std::unique_ptr<Mesh>> m_textMeshes;
};

class Render3d {
public:
    explicit Render3d(Batch3d* batch = nullptr);

    Render3d(const Render3d&) = delete;
    Render3d& operator=(const Render3d&) = delete;
    Render3d(Render3d&&) = delete;
    Render3d& operator=(Render3d&&) = delete;

    void begin(Batch3d* batch = nullptr, const Render3dSettings& settings = {});
    void end();

    // Frame-Session fuer mehrere Batches: alle eingereichten Batches landen in
    // einem gemeinsamen Frame (eine Tiefe, ein Schattenpass, ein Tonemap).
    // Die Batches muessen bis endFrame() am Leben bleiben.
    void beginFrame(const Render3dSettings& settings);
    void submitBatch(const Batch3d& batch);
    void endFrame();

    [[nodiscard]] bool isFrameActive() const noexcept { return m_frameActive; }

    [[nodiscard]] Batch3d* getBatch() const noexcept {
        return m_activeBatch != nullptr ? m_activeBatch : m_batch;
    }
    [[nodiscard]] bool isActive() const noexcept { return m_active; }
    [[nodiscard]] const Render3dStats& getStats() const noexcept { return m_stats; }

private:
    Batch3d*         m_batch{nullptr};
    Batch3d*         m_activeBatch{nullptr};
    Render3dStats    m_stats{};
    bool             m_active{false};

    std::vector<const Batch3d*> m_frameBatches;
    Render3dSettings            m_frameSettings{};
    bool                        m_frameActive{false};
};

[[nodiscard]] Batch3d&  GetDefaultBatch3d();
[[nodiscard]] Render3d& GetDefaultRender3d();

// ─── Sammlung ───────────────────────────────────────────────────────────────
void BeginBatch3d(Batch3d* batch = nullptr);
void EndBatch3d();

// ─── Rendering ──────────────────────────────────────────────────────────────
void BeginRender3d(Batch3d* batch = nullptr, const Render3dSettings& settings = {});
void EndRender3d();

// Mehrere Batches pro Frame. BeginFrame3d/SubmitBatch3d/EndFrame3d entsprechen
// beginFrame()/submitBatch()/endFrame() des Renderers.
void BeginFrame3d(const Render3dSettings& settings);
void SubmitBatch3d(const Batch3d& batch);
void EndFrame3d();

[[nodiscard]] const Render3dStats& GetLastRender3dStats();

// ─── Zeichnen ───────────────────────────────────────────────────────────────
void DrawMesh(const Mesh& mesh, const mat4& transform);
void DrawMesh(const Mesh& mesh, const mat4& transform, const Material& material);

// Baut das komplette Text-Mesh einmalig. Für statischen Text, der sich nur per
// Transform bewegt, ist das deutlich günstiger als DrawText(), das die
// Geometrie bei jedem Aufruf neu aus den Glyphen-Meshes zusammensetzt.
// Das Ergebnis kann mit DrawMesh() beliebig oft gezeichnet werden; es muss
// nur bis zum Ende des jeweiligen Frames am Leben bleiben.
[[nodiscard]] Mesh BuildTextMesh(const Font3d& font, std::string_view text, f32 size,
                                 f32 depth, MeshQuality quality = MeshQuality::Normal);

// Prozedurale Einheitsprimitive. Zentriert im Ursprung, Ausdehnung 1
// (Kegel/Zylinder von y = -0.5 bis y = +0.5).
void DrawPlane(const mat4& transform, Color color);
void DrawPlane(const mat4& transform, const Material& material);
void DrawPlane(vec3 center, vec2 size, Color color);
void DrawPlane(vec3 center, vec2 size, const Material& material);

void DrawCube(const mat4& transform, Color color);
void DrawCube(const mat4& transform, const Material& material);

void DrawBox(vec3 center, vec3 size, Color color);
void DrawBox(vec3 center, vec3 size, const Material& material);

void DrawTetrahedron(const mat4& transform, Color color);
void DrawTetrahedron(const mat4& transform, const Material& material);

void DrawSphere(const mat4& transform, Color color, u32 segments = 32, u32 rings = 16);
void DrawSphere(const mat4& transform, const Material& material, u32 segments = 32,
                u32 rings = 16);

void DrawCone(const mat4& transform, Color color, u32 segments = 32);
void DrawCone(const mat4& transform, const Material& material, u32 segments = 32);

void DrawCylinder(const mat4& transform, Color color, u32 segments = 32);
void DrawCylinder(const mat4& transform, const Material& material, u32 segments = 32);

void DrawPyramid(const mat4& transform, Color color);
void DrawPyramid(const mat4& transform, const Material& material);

void DrawTorus(const mat4& transform, Color color, u32 majorSegments = 32,
               u32 minorSegments = 16);
void DrawTorus(const mat4& transform, const Material& material, u32 majorSegments = 32,
               u32 minorSegments = 16);

void DrawKnot(const mat4& transform, Color color, u32 segments = 128,
              u32 tubeSegments = 16, u32 p = 2, u32 q = 3);
void DrawKnot(const mat4& transform, const Material& material, u32 segments = 128,
              u32 tubeSegments = 16, u32 p = 2, u32 q = 3);

// 3D-Text aus Font3d. Die Glyphen liegen in der XY-Ebene und schauen nach +Z,
// position ist der Grundlinien-Startpunkt. size ist die Weltskalierung pro
// EM-Einheit, depth die Extrusionstiefe in EM-Einheiten.
void DrawText(const Font3d& font, std::string_view text, vec3 position, f32 size,
              f32 depth, Color color, MeshQuality quality = MeshQuality::Normal);
void DrawText(const Font3d& font, std::string_view text, const mat4& transform, f32 size,
              f32 depth, Color color, MeshQuality quality = MeshQuality::Normal);
void DrawText(const Font3d& font, std::string_view text, vec3 position, f32 size,
              f32 depth, const Material& material,
              MeshQuality quality = MeshQuality::Normal);
void DrawText(const Font3d& font, std::string_view text, const mat4& transform, f32 size,
              f32 depth, const Material& material,
              MeshQuality quality = MeshQuality::Normal);

}  // namespace sgl
