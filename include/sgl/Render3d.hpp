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
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "AssetRegistry.hpp"
#include "Camera3d.hpp"
#include "Color.hpp"
#include "Framebuffer.hpp"
#include "MeshFont.hpp"
#include "Model.hpp"
#include "PostProcess.hpp"
#include "RenderContent.hpp"
#include "ShapeMeshes.hpp"
#include "Types.hpp"

namespace sgl {

class Mesh;
class Material;
class ShaderBackground;
class SkyDome;
class Skybox;

// Gruppen-Hinweis einer Instanz. Er stammt von der Extraktion (Engine-Draw-Gruppe)
// und ist der Sortierschluessel des Renderers. kNoDrawGroup3d bedeutet: kein
// Hinweis, der Renderer nutzt seine eigene kanonische Reihenfolge.
inline constexpr u32 kNoDrawGroup3d = 0xFFFFFFFFu;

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
    // Optionaler Vollbild-Hintergrund aus einem frei definierten
    // Fragment-Shader. Wird wie ein Himmel vor der Szene ins HDR-Ziel
    // gezeichnet; skyDome und skybox haben Vorrang, falls beide gesetzt sind.
    const ShaderBackground* shaderBackground{nullptr};
    bool         frustumCulling{true};
    bool         gpuCulling{true};
    // Frames, die ein Mesh ohne Verwendung im Geometrie-Pool überleben darf,
    // bevor seine Range freigegeben wird. 0 = sofort entfernen.
    u64          meshGraceFrames{120};
    // Harte Obergrenze fuer die Anzahl der Mesh-Ranges im Pool. 0 = unbegrenzt.
    // Ueberzaehlige Ranges, die im aktuellen Frame nicht gebraucht werden, weichen
    // zuerst (am laengsten ungenutzte zuerst).
    std::size_t  maxPoolMeshes{0};
    // Harte Obergrenze fuer die GPU-Bytes des Pools (Vertex- plus Index-Puffer).
    // 0 = unbegrenzt. Ueberschuessiger toter Raum wird durch einen kompakten
    // Neuaufbau zurueckgewonnen; braucht der Frame mehr, ueberschreitet der Pool
    // die Grenze voruebergehend.
    std::size_t  maxPoolBytes{0};
    // Intervall fuer den gezielten Compaction-Zeitpunkt: alle so vielen Frames wird
    // der Pool kompakt neu aufgebaut, wenn mindestens ein Viertel des Raums tot ist.
    // 0 = nur bei Fragmentierung oder Byte-Grenze.
    u64          poolCompactionFrames{240};
    // Harte Obergrenze fuer die GPU-Bytes der persistenten Instanzpuffer
    // (Instanzmatrizen und Instanzkommandos). 0 = unbegrenzt. Braucht ein Frame
    // mehr, ueberschreiten die Puffer die Grenze voruebergehend.
    std::size_t  maxInstanceBytes{0};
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

    // kumulative Diagnose-Zaehler fuer den aktuellen RenderDevice. Sie ermoeglichen
    // Tests fuer persistente Geometrie: gleiche Meshes duerfen den Geometrie-Pool
    // nicht pro Frame neu aufbauen, Transform-Aenderungen erhoehen nur Instanzdaten.
    u64          geometryPoolRebuilds{0};
    u64          geometryPoolCacheHits{0};
    u64          geometryPoolMeshes{0};
    u64          geometryPoolRevision{0};
    u64          geometryPoolAppends{0};
    u64          geometryPoolUpdates{0};
    u64          geometryPoolRebinds{0};
    // Pool-Eintraege, die nach Ablauf der Karenzzeit endgueltig entfernt wurden.
    u64          geometryPoolEvictions{0};
    // Kompakte Neuaufbauten aus dem Intervall `poolCompactionFrames` (ohne
    // Fragmentierungsregel).
    u64          geometryPoolCompactions{0};
    // Allocated GPU-Bytes des Geometrie-Pools (Vertex- plus Index-Puffer).
    u64          geometryPoolBytes{0};
    // Allocated GPU-Bytes der persistenten Instanzpuffer (Matrizen plus Kommandos).
    u64          instanceBytes{0};
    u64          materialUploads{0};
    u64          materialRebinds{0};
    u64          materialCacheSize{0};
    u64          instanceUploads{0};
    u64          instanceUploadSkips{0};
    // Instanzmatrizen, die nach einer Einzel-Aenderung gezielt nachgeladen wurden.
    u64          instanceSlotUploads{0};
    u64          batchLayoutRebuilds{0};
    u64          batchLayoutCacheHits{0};
    u64          frameLayoutRebuilds{0};
    u64          frameLayoutCacheHits{0};
};

// ─── Batch ──────────────────────────────────────────────────────────────────

class Batch3d {
public:
    Batch3d();
    ~Batch3d();

    Batch3d(const Batch3d&) = delete;
    Batch3d& operator=(const Batch3d&) = delete;
    Batch3d(Batch3d&&) noexcept = default;
    Batch3d& operator=(Batch3d&&) noexcept = default;

    void clear();

    // Direkte Instanzabgabe ohne Sammel-Modus. Damit lassen sich persistente
    // Batches (statische Szene) unveraendert halten und pro Frame erneut
    // einreichen. Die optionalen AssetIds tragen die stabile Identitaet der
    // Ressourcen bis in den GPU-Cache. Der optionale Gruppen-Hinweis uebernimmt
    // die Draw-Gruppe der Extraktion: siehe kNoDrawGroup3d.
    void addInstance(const Mesh& mesh, const mat4& transform,
                     const Material* material = nullptr,
                     AssetId meshId = {}, AssetId materialId = {},
                     u32 group = kNoDrawGroup3d,
                     RenderContentKind kind = RenderContentKind::Unknown);

    // Feingranulare Aenderung einer Instanz eines persistenten Batches: nur die
    // Transform-Matrix wird ersetzt, Instanzmenge und Reihenfolge bleiben gleich.
    // Der Renderer kann deshalb einzelne Instanzdaten nachladen, statt den ganzen
    // Frame-Block neu hochzuladen. Liefert false, wenn der Index ungueltig ist
    // oder die Matrix bereits denselben Inhalt hat.
    bool setInstanceTransform(std::size_t index, const mat4& transform);

    [[nodiscard]] bool isEmpty() const noexcept { return m_instances.empty(); }
    [[nodiscard]] std::size_t getInstanceCount() const noexcept { return m_instances.size(); }

    // Identitaet und Aenderungsstand des Batches. Der Renderer darf ein einmal
    // aufgebautes Batch-Layout (Sortierung und Gruppengrenzen) nur wiederholen,
    // wenn Id und Revision unveraendert sind.
    [[nodiscard]] u64 getId() const noexcept { return m_id; }
    [[nodiscard]] u64 getRevision() const noexcept { return m_revision; }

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

        // Optionale AssetIds der Extraktion. Sie sind die stabile Identitaet der
        // Ressourcen; der Cache-Schluessel im Renderer bleibt der Objektzeiger.
        AssetId          meshId{};
        AssetId          materialId{};

        // Draw-Gruppe der Extraktion (kNoDrawGroup3d ohne Hinweis). Gleiche
        // Hinweise bedeuten dieselbe Engine-Gruppe.
        u32              group{kNoDrawGroup3d};

        // Inhalt der Instanz: Primitive, Form, Mesh-Asset oder Text. Der Renderer
        // gibt ihn in den Draw-Bereichen zurueck.
        RenderContentKind kind{RenderContentKind::Unknown};
    };

private:
    friend struct detail::Batch3dAccess;

    u64                          m_id{0};
    u64                          m_revision{0};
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

// Kompakte Ein-Zeilen-Diagnose fuer HUD/Debug-Overlay. Die Zaehler stammen aus
// dem letzten Frame; Upload-Zaehler sind kumulativ pro RenderDevice.
[[nodiscard]] std::string FormatRender3dStats(const Render3dStats& stats);

// ─── GPU-Cache-Diagnose ─────────────────────────────────────────────────────

// Momentaufnahme eines Geometrie-Pool-Eintrags. Enthaelt keine GL-Handles.
struct MeshCacheInfo3d {
    const Mesh* mesh{nullptr};
    u32         vertexCount{0};
    u32         indexCount{0};
    i32         baseVertex{0};
    u64         revision{0};
    Aabb        bounds{};
    AssetId     assetId{};

    // Frame, in dem der Eintrag zuletzt benutzt wurde (Karenzzeit-Diagnose).
    u64         lastUse{0};
};

// Draw-Modus einer Gruppe des letzten Frames: Dreiecke oder Linien. Er folgt der
// Inhaltart (RenderContentKind::Line -> Linien) und ist die Diagnose dafuer, womit
// eine Gruppe tatsaechlich gezeichnet wurde.
enum class RenderDrawMode3d : u8 {
    Triangles = 0,
    Lines     = 1,
};

// Momentaufnahme eines Draw-Bereichs des letzten 3D-Frames: die GPU-Ranges, auf die
// eine Draw-Gruppe abgebildet wird (Index- und Vertex-Range des Meshes, Instanzblock
// des Frames). Enthaelt keine GL-Handles.
struct DrawRangeInfo3d {
    const Mesh*      mesh{nullptr};
    const Material*  material{nullptr};
    AssetId          meshId{};
    AssetId          materialId{};

    // Draw-Gruppe der Extraktion, kNoDrawGroup3d bei Instanzen ohne Hinweis.
    u32              group{kNoDrawGroup3d};

    // Inhalt der Gruppe: Primitive, Form, Mesh-Asset, Text oder unbekannt.
    RenderContentKind contentKind{RenderContentKind::Unknown};

    // Womit die Gruppe gezeichnet wurde: GL_TRIANGLES oder GL_LINES.
    RenderDrawMode3d  drawMode{RenderDrawMode3d::Triangles};

    // Ob die Gruppe in die Schattenpaelle gezeichnet wird (folgt dem Material).
    bool              castsShadow{true};

    // Range im Index-Puffer des Geometrie-Pools.
    u32              firstIndex{0};
    u32              indexCount{0};
    // Range im Vertex-Puffer des Geometrie-Pools.
    i32              baseVertex{0};

    // Bereich der Instanzmatrizen dieses Frames.
    u32              instanceOffset{0};
    u32              instanceCount{0};
};

// Momentaufnahme eines Material-Cache-Eintrags. Enthaelt keine GL-Handles.
struct MaterialCacheInfo3d {
    const Material* material{nullptr};
    u64             materialId{0};
    u32             textureCount{0};
    bool            bindless{false};
    AssetId         assetId{};
};

// Liefert die Cache-Eintraege des aktiven OpenGL-Kontexts, sortiert nach
// Objektadresse. Ohne aktiven Kontext ist das Ergebnis leer.
[[nodiscard]] std::vector<MeshCacheInfo3d> GetRender3dMeshCacheInfo();
[[nodiscard]] std::vector<MaterialCacheInfo3d> GetRender3dMaterialCacheInfo();

// Liefert die Draw-Bereiche des letzten 3D-Frames in Draw-Reihenfolge: pro Gruppe
// Mesh-, Material- und Instanzbereich samt Index- und Vertex-Range. Damit lassen
// sich die Draw-Gruppen der Engine gegen die Bereiche auf der GPU pruefen. Ohne
// aktiven Kontext oder ohne gezeichneten Frame ist das Ergebnis leer.
[[nodiscard]] std::vector<DrawRangeInfo3d> GetRender3dDrawRanges();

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

// Haelt von BuildTextMesh erzeugte Meshes fuer statischen 3D-Text. Der Cache ist
// CPU-seitig und enthaelt keine GL-Handles. Der Font muss stabil bleiben oder vor
// Verschiebung/Zerstoerung clear() aufgerufen werden.
class TextMeshCache3d {
public:
    TextMeshCache3d() = default;
    ~TextMeshCache3d();

    TextMeshCache3d(const TextMeshCache3d&) = delete;
    TextMeshCache3d& operator=(const TextMeshCache3d&) = delete;
    TextMeshCache3d(TextMeshCache3d&&) noexcept;
    TextMeshCache3d& operator=(TextMeshCache3d&&) noexcept;

    [[nodiscard]] const Mesh& getOrCreate(const Font3d& font, std::string_view text, f32 size,
                                          f32 depth, MeshQuality quality = MeshQuality::Normal);

    [[nodiscard]] std::shared_ptr<Mesh> getShared(const Font3d& font, std::string_view text,
                                                  f32 size, f32 depth,
                                                  MeshQuality quality = MeshQuality::Normal);

    void clear() noexcept;
    [[nodiscard]] std::size_t size() const noexcept;

private:
    struct Key {
        const void*  font{nullptr};
        std::string  text;
        f32          size{0.0f};
        f32          depth{0.0f};
        MeshQuality  quality{MeshQuality::Normal};

        bool operator==(const Key& other) const noexcept {
            return font == other.font && text == other.text && size == other.size &&
                   depth == other.depth && quality == other.quality;
        }
    };

    struct KeyHash {
        std::size_t operator()(const Key& key) const noexcept;
    };

    std::unordered_map<Key, std::shared_ptr<Mesh>, KeyHash> m_meshes;
};

// Haelt statische Form-Meshes (Rechteck, Kreis, Ellipse, Polygon, Spline) als
// 3D-Meshes in der Ebene z = 0. Der Cache ist CPU-seitig und enthaelt keine
// GL-Handles: dieselbe Form wird nur einmal tesselliert und danach instanziiert.
class ShapeMeshCache3d {
public:
    ShapeMeshCache3d() = default;
    ~ShapeMeshCache3d();

    ShapeMeshCache3d(const ShapeMeshCache3d&) = delete;
    ShapeMeshCache3d& operator=(const ShapeMeshCache3d&) = delete;
    ShapeMeshCache3d(ShapeMeshCache3d&&) noexcept;
    ShapeMeshCache3d& operator=(ShapeMeshCache3d&&) noexcept;

    [[nodiscard]] std::shared_ptr<Mesh> getShared(const ShapeDescription& description);

    void clear() noexcept;
    [[nodiscard]] std::size_t size() const noexcept;

private:
    struct KeyHash {
        std::size_t operator()(const ShapeDescription& description) const noexcept;
    };

    std::unordered_map<ShapeDescription, std::shared_ptr<Mesh>, KeyHash> m_meshes;
};

// Prozedurale Einheitsprimitive. Zentriert im Ursprung, Ausdehnung 1
// (Kegel/Zylinder von y = -0.5 bis y = +0.5).
// Einheitsprimitive als CPU-Mesh. GetPrimitiveMesh3d() liefert dafuer stabile
// Mesh-Objekte: gleiche Argumente ergeben dasselbe Mesh (leb bis Programmende),
// ohne GL-Handles nach außen.
enum class PrimitiveKind3d : u8 {
    Plane,
    Cube,
    Tetrahedron,
    Sphere,
    Cone,
    Cylinder,
    Pyramid,
    Torus,
    Knot,
};

// Segmente/Ringe je Primitive: Sphere(segments, rings), Cone(segments),
// Cylinder(segments), Torus(majorSegments, minorSegments),
// Knot(segments, tubeSegments, p, q). 0 bedeutet "Standardwert".
[[nodiscard]] const Mesh& GetPrimitiveMesh3d(PrimitiveKind3d kind, u32 arg0 = 0u,
                                             u32 arg1 = 0u, u32 arg2 = 0u, u32 arg3 = 0u);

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
