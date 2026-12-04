# Rendering-Architektur: Implementierungsnotizen

Stand: 2026-12-04

Diese Datei ist das durable Arbeitsgedächtnis für die Umsetzung des Plans
`plaene/rendering-architecture.md`. Sie dokumentiert, was bereits implementiert,
verifiziert und noch offen ist.

---

## 1. Architekturziel

Die Runtime-Zielarchitektur ist:

- genau ein Fenster,
- genau ein OpenGL-Kontext,
- genau ein globales Fenster-Handle,
- genau eine zentrale Input-Quelle,
- ECS/flecs für Szenenobjekte,
- keine GL-Objekte in ECS-Komponenten,
- statische Meshes persistent,
- dynamische Instanzen/Transforms/Materialien pro Frame änderbar.

Multi-Window, Shared Contexts und Kontext-Switching sind bewusst nicht Ziel der
Runtime-Architektur.

---

## 2. Umgesetzte Bausteine

### 2.1 Single-Window-Fassade

Öffentliche API in `include/sgl/Window.hpp`:

```cpp
std::expected<Window*, Error> CreateMainWindow(const WindowHints& hints);
std::expected<Window*, Error> CreateMainWindow(
    i32 width, i32 height, std::string_view title, i32 samples = 4);

Window* GetMainWindow() noexcept;
bool HasMainWindow() noexcept;
void DestroyMainWindow() noexcept;
```

Interne Registry in `src/backend/Backend.hpp` / `src/common/Backend.cpp`:

```cpp
namespace sgl::detail {
Window* GetMainWindow() noexcept;
void SetMainWindow(Window* window) noexcept;
void ClearMainWindowIf(Window* window) noexcept;
}
```

Verhalten:

- `CreateMainWindow()` erzeugt genau ein Bibliothek-owned Hauptfenster.
- Bei erneutem Aufruf wird das bestehende Hauptfenster zurückgegeben.
- `GetMainWindow()` liefert das registrierte Hauptfenster.
- Für ältere Beispiele, die nur `CreateWindow()`/`InitWindow()` benutzen, fällt
  `GetMainWindow()` bewusst auf das aktuelle Fenster zurück.
- `Window::~Window()` entfernt das eigene Handle aus der Registry.
- `TerminatePlatform()` und `Terminate()` bereinigen das globale Handle.

Geänderte Dateien:

- `include/sgl/Window.hpp`
- `src/common/Window.cpp`
- `src/common/Backend.cpp`
- `src/backend/Backend.hpp`
- `src/common/Init.cpp`

---

### 2.2 Zentrale Input-Fassade

Neue öffentliche Engine-Schicht:

- `include/sgl/engine/InputSystem.hpp`
- `src/engine/InputSystem.cpp`

Wichtige Typen:

```cpp
namespace sgl::engine {

struct InputState {
    vec2 move{0.0f};
    vec2 look{0.0f};
    vec2 mouse{0.0f};
    vec2 mouseDelta{0.0f};
    vec2 wheel{0.0f};

    bool fire{false};
    bool primaryDown{false};
    bool quit{false};
    bool gamepadConnected{false};
};

class InputSystem {
    // ...
};

std::shared_ptr<InputSystem> RegisterInputSystem(
    flecs::world& world, scene::Scene& scene,
    std::shared_ptr<InputSystem> system = nullptr);

}  // namespace sgl::engine
```

Standardaktionen:

- `move`: `A/D` und `W/S`
- `look`: `Left/Right` und `Up/Down`
- `fire`: `Space`
- `primary`: linke Maustaste
- `quit`: `Escape`

ECS-Integration:

- `RegisterInputSystem()` setzt `engine::InputState` als Singleton in der Welt.
- Es registriert ein flecs-System in `flecs::PreUpdate`.
- Gameplay-Systeme lesen nur `engine::InputState`, nicht verstreut
  `IsKeyDown()`/`GetMouseDelta()`.

Kompatibilität:

- Die bestehende `engine::InputMap` bleibt erhalten.
- `InputSystem` besitzt eine `InputMap` und kann bei Bedarf eine externe Map
  verwenden.
- `App::getInputMap()` funktioniert weiterhin.
- `App::getInputSystem()` ist neu.

Geänderte Dateien:

- `include/sgl/engine/InputSystem.hpp`
- `src/engine/InputSystem.cpp`
- `include/sgl/engine.hpp`
- `cmake/sgl_sources.cmake`
- `include/sgl/App.hpp`
- `src/common/App.cpp`

---

### 2.3 ECS-Lebensdauer-Marker

In `include/sgl/engine/RenderComponents.hpp` ergänzt:

```cpp
struct StaticRender {};
struct DynamicRender {};
struct RenderDirty {};
```

Regeln:

- Diese Marker enthalten keine GL-Handles.
- Sie dürfen in flecs-Archetypen verschoben werden.
- Sie sind Vorbereitung für spätere Extract-/InstanceBuffer-Systeme.

---

### 2.4 ECS-Beispiele

Neue Beispiele:

- `examples/2d/2d_ecs.cpp`
- `examples/3d/3d_ecs.cpp`

Beide Beispiele zeigen:

- `CreateMainWindow()`
- `sgl::Scene`
- `sgl::engine::FrameGraph`
- `sgl::engine::RegisterInputSystem()`
- `sgl::engine::RegisterRenderSystem()`
- flecs-Systeme für Bewegung/Kamera
- HUD über `engine::Text2d`
- `engine::InputState` als einzige Input-Quelle

2D-Beispiel:

- prozedurales CPU-Bild wird zu `SpriteRenderer`
- `pixelSpace`-Kamera für 2D-Pixelkoordinaten
- WASD bewegt Spieler
- ESC beendet

3D-Beispiel:

- prozedurale Unit-Cube-Mesh als CPU-Mesh
- ein statischer Boden
- ein dynamischer Spieler
- 120 Cube-Instanzen
- Kamera-/Spieler-Systeme lesen `engine::InputState`
- `StaticRender`/`DynamicRender` werden als Marker gesetzt

Geänderte Beispiel-Konfiguration:

- `examples/2d/CMakeLists.txt`
- `examples/3d/CMakeLists.txt`
- `examples/2d/2d_scratch.cpp` nutzt jetzt `CreateMainWindow()`/`DestroyMainWindow()`

---

### 2.5 AssetRegistry und AssetHandles

Neuer Header:

- `include/sgl/AssetRegistry.hpp`

Typen:

```cpp
struct AssetId {
    u32 index{0};
    u32 generation{0};
};

template <typename T>
struct AssetHandle {
    AssetId id{};
};

class AssetRegistry {
    // add/remove/contains/name/size/capacity/clear
};
```

Regeln:

- Handles sind kopierbar und typgetrennt.
- Entfernte Handles bleiben über die Generation ungültig, auch wenn der Slot
  wiederverwendet wird.
- Die Registry besitzt keine GL- oder Fensterressourcen.

---

### 2.6 RenderInstance, InstanceBuffer, DrawGroups und SlotAllocator

Neuer Header:

- `include/sgl/engine/RenderInstance.hpp`

Wichtige Typen:

```cpp
struct RenderInstance {
    u32 slot{kInvalidRenderSlot};
};

struct RenderInstanceRecord {
    mat4 transform{1.0f};
    const Mesh* mesh{nullptr};
    const Material* material{nullptr};
    AssetId meshId{};
    AssetId materialId{};
    u32 flags{0};
    u32 slot{kInvalidRenderSlot};
};

struct DrawGroup {
    const Mesh* mesh{nullptr};
    const Material* material{nullptr};
    AssetId meshId{};
    AssetId materialId{};
    u32 firstInstance{0};
    u32 instanceCount{0};
};

class InstanceBuffer;
class RenderSlotAllocator;
std::vector<DrawGroup> BuildDrawGroups(std::span<RenderInstanceRecord> records);
```

Regeln:

- Instanzrecords enthalten keine GL-Handles.
- `BuildDrawGroups` sortiert stabil nach Mesh und Material und berechnet Offsets.
- `RenderSlotAllocator` nutzt eine Free-List und erhöht den High-Watermark nicht
  bei Wiederverwendung.

---

### 2.7 ExtractSystem

Neue Dateien:

- `include/sgl/engine/ExtractSystem.hpp`
- `src/engine/ExtractSystem.cpp`

Aufgaben:

- ECS-`MeshRenderer`/`Transform` in `RenderInstanceRecord` übersetzen.
- Statische Records cached halten und nur bei `RenderDirty` oder Strukturänderung
  neu aufbauen.
- Dynamische Records pro Frame neu extrahieren.
- `RenderInstance`-Slots über Observer allokieren und bei Entity-Zerstoerung
  freigeben.
- Draw-Gruppen nach Mesh/Material erzeugen.

Observer:

- `Transform` + `MeshRenderer` bei `OnSet` -> `RenderDirty`
- `MeshRenderer` bei `OnSet` -> `RenderDirty`
- `RenderInstance` bei `OnAdd` -> Slot allokieren
- `RenderInstance` bei `OnRemove` -> Slot freigeben

Wichtig:

- Die Observer-Namen sind pro `ExtractSystem`-Instanz eindeutig.
- Slot-Observer halten den Allocator über `shared_ptr`, damit sie nicht auf ein
  bereits zerstörtes `ExtractSystem` zeigen.

---

### 2.8 RenderSystem nutzt ExtractSystem

`RenderSystem` besitzt jetzt intern ein `ExtractSystem` und ruft in
`collectMeshes()`:

```cpp
m_extract.onExtract(scene);
```

Anschließend werden die statischen und dynamischen Records in den bestehenden
`Batch3d` übersetzt und weiterhin nach Opaque/Transparent und ViewDepth sortiert.

Neue Diagnosezugriffe:

```cpp
renderSystem.staticMeshCount();
renderSystem.dynamicMeshCount();
renderSystem.drawGroupCount();
renderSystem.extractSystem();
```

Damit ist die ECS-Seite der statischen/dynamischen Trennung implementiert; der
bestehende `Render3d`-Renderer bleibt als GPU-Pfad erhalten.

---

### 2.9 Render3d-Diagnosezaehler und Debug-Overlay

`Render3dStats` enthält jetzt kumulative Zaehler:

```cpp
u64 geometryPoolRebuilds;
u64 geometryPoolCacheHits;
u64 geometryPoolMeshes;
u64 geometryPoolRevision;
u64 materialUploads;
u64 materialCacheSize;
u64 instanceUploads;
```

Neue Funktion:

```cpp
std::string FormatRender3dStats(const Render3dStats& stats);
```

Die ECS-Beispiele zeigen die Werte als HUD-Zeile:

- `examples/2d/2d_ecs.cpp`
- `examples/3d/3d_ecs.cpp`

---

### 2.10 StaticBatch2d

Neue Dateien:

- `include/sgl/StaticBatch2d.hpp`
- `src/gl/StaticBatch2d.cpp`

Aufgaben:

- Statische 2D-Formen als CPU-Kommandos sammeln.
- `build()` erzeugt einmal Vertex-/Indexdaten in einem `Batch2d`.
- Ohne neue Kommandos bleibt der Batch unveraendert.
- Der fertige Batch kann pro Frame ueber `FrameGraph::submit2d()` eingereicht
  werden.

Beispiel:

```cpp
sgl::StaticBatch2d level;
level.addRectangle(...);
level.addCircle(...);
level.addPolyline(points, color, 3.0f);
level.build();

graph.submit2d(level.batch(), mat3(1.0f));
```

Der `2d_ecs`-Beispiel nutzt das fuer einen statischen Hintergrund.

---

### 2.11 TextMeshCache3d

Neue API in `include/sgl/Render3d.hpp`:

```cpp
class TextMeshCache3d {
    const Mesh& getOrCreate(const Font3d& font, std::string_view text,
                            f32 size, f32 depth, MeshQuality quality);
    std::shared_ptr<Mesh> getShared(const Font3d& font, std::string_view text,
                                    f32 size, f32 depth, MeshQuality quality);
};
```

Regeln:

- Der Cache schluesselt nach Font-Objekt, Text, Groesse, Tiefe und Qualitaet.
- Er haelt CPU-`Mesh`-Objekte, keine GL-Handles.
- `getShared()` liefert einen `shared_ptr<Mesh>` fuer `MeshRenderer`.
- Der `3d_ecs`-Beispiel erzeugt statischen 3D-Text einmal und zeichnet ihn als
  normales `StaticRender`-Mesh.

---

### 2.12 GpuMesh3d und Pool-Revision

Der interne 3D-Geometrie-Cache nutzt jetzt eine explizitere Struktur:

```cpp
struct GpuMesh3d {
    u32 firstIndex;
    u32 indexCount;
    i32 baseVertex;
    Aabb bounds;
    const void* vertexData;
    std::size_t vertexCount;
    const void* indexData;
    std::size_t indexCountCpu;
    u64 revision;
};
```

Der `GeometryPool3d` traegt eine `revision`, die bei jedem echten Rebuild steigt.
Cache-Hits veraendern die Revision nicht.

Damit ist die GPU-Cache-Invalidierung intern klarer:

- gleicher Mesh-Set und gleiche Datenzeiger/-groessen -> Cache-Hit
- geaenderte Meshdaten oder anderer Mesh-Set -> Rebuild und neue Revision

---

### 2.13 PrimitiveCache3d-Test

Der interne Primitive-Cache in `src/gl/Primitives3d.hpp` liefert fuer denselben
`PrimitiveKey` dasselbe `Mesh`-Objekt. Der neue Test prueft:

- gleicher Schluessel -> gleiche Mesh-Adresse
- unterschiedliche Segmentzahlen -> unterschiedliche Meshes
- Primitive-Meshes sind nicht leer

---

### 2.14 Material-Revision

`Material::getId()` ist jetzt eine echte Aenderungsrevision:

- neue Materialinstanz bekommt eine neue ID,
- Setter wie `setAlbedo()`, `setMetallic()`, `setRoughness()`, `setNormal()`,
  `setEmissive()` und die glTF-Parameter erhoehen `m_id`,
- `Render3d` invalidiert den Material-Cache ueber `Material::getId()`.

Neuer Test:

- `tests/test_render_cache.cpp`
  - `[render3d][cache][material]`
  - gleiches Mesh und gleiche Geometrie bleiben im Geometrie-Pool,
  - Material-Aenderung erhoht nur `materialUploads`.

---

### 2.15 AppendBatch2d und 2D-Batch-Lebensdauer

`Render2d` hat eine neue Sammlungsfunktion:

```cpp
BeginBatch2d(&batch);   // Batch leeren und sammeln
AppendBatch2d(&batch);  // vorhandenen Batch weiterfuellen
EndBatch2d();
```

Das behebt einen alten `RenderSystem`-Bug: Text wurde nach den Sprites in
denselben `Batch2d` gezeichnet, aber mit `BeginBatch2d()`. Das haette die
Sprites geloescht. Jetzt nutzt `RenderSystem::onRender()` `AppendBatch2d()` fuer
Text nach Sprites.

Test:

- `tests/test_static_batch2d.cpp`
  - `[render2d][appendbatch]`
  - vorhandene Kommandos und Vertexdaten bleiben nach `AppendBatch2d()` erhalten

---

### 2.16 Text3d ECS-Komponente

Neue ECS-Komponente in `include/sgl/engine/RenderComponents.hpp`:

```cpp
struct Text3d {
    std::shared_ptr<Font3d> font;
    std::string text;
    f32 size{1.0f};
    f32 depth{0.2f};
    MeshQuality quality{MeshQuality::Normal};
    std::shared_ptr<Material> material;
    bool visible{true};
};
```

`RenderSystem` besitzt jetzt einen `TextMeshCache3d` und zeichnet `Text3d`
während des 3D-Batches. Das Text-Mesh wird pro Font/Text/Size/Depth/Quality
gecacht und danach als normales Mesh gezeichnet. Diagnose:
`renderSystem.textMeshCacheSize()`.

Der `3d_ecs`-Beispiel nutzt `Text3d` statt eines manuell erzeugten
`MeshRenderer`-Text-Meshes.

Test:

- `tests/test_render_system_text3d.cpp`
  - `RenderSystem` erzeugt aus einer `Text3d`-Komponente einen Batch3D-Instanz-
    Eintrag.

---

### 2.17 RenderSystem besitzt StaticBatch2d

Der `RenderSystem` hat jetzt einen eigenen statischen 2D-Bau:

```cpp
sgl::StaticBatch2d& level = renderSystem.staticBatch2d();
level.addRectangle(...);
level.addCircle(...);
level.addPolyline(points, color, 3.0f);
```

`onRender()` ruft `m_static2d.build()` und reicht den fertigen Batch vor den
dynamischen 2D-Kommandos über `FrameGraph::submit2d()` ein. Ohne neue Kommandos
bleibt der Batch unveraendert.

Das `2d_ecs`-Beispiel nutzt diese API, statt einen eigenen `StaticBatch2d` zu
besitzen und manuell einzureichen.

Test:

- `tests/test_render_system_static2d.cpp`
  - der Batch wird pro Frame genau einmal eingereicht
  - ohne neue Kommandos bleibt die Vertexanzahl identisch
  - nach einem neuen Kommando wird der Batch neu gebaut

---

### 2.18 Persistenter statischer 3D-Batch

Neue oeffentliche API in `include/sgl/Render3d.hpp`:

```cpp
Batch3d batch;
batch.addInstance(mesh, transform, &material); // material optional
```

`addInstance()` fuellt einen `Batch3d` direkt, ohne den Sammel-Modus
(`BeginBatch3d()`/`DrawMesh()`). Damit kann der Engine-Layer einen Batch einmal
bauen und unveraendert pro Frame erneut einreichen.

`ExtractSystem` zaehlt seine statische Revision:

```cpp
u64 staticRevision() const; // steigt nur bei echtem Rebuild der statischen Records
```

`RenderSystem` nutzt beides:

- `staticBatch3d()` ist der persistent Batch der statischen Szene.
- Er wird nur neu gebaut, wenn `ExtractSystem::staticRevision()` steigt oder sich
  die Kameraansicht aendert.
- `staticBatchRebuilds()` zaehlt die echten Rebuilds.
- `onRender()` reicht zuerst den statischen Batch ein, danach den dynamischen
  Batch und danach die 2D-Batches.
- Statische Instanzen werden nicht mehr pro Frame sortiert und neu in den Batch
  geschrieben; nur dynamische Instanzen durchlaufen den Per-Frame-Pfad.

Tests:

- `tests/test_render_system_static.cpp`
  - `[engine][rendersystem][staticbatch3d]`
  - ohne Aenderung bleibt `staticBatchRebuilds()` konstant
  - Transform-Aenderung an einer dynamischen Instanz erzwingt keinen statischen
    Rebuild
  - Transform-Aenderung an einer statischen Instanz erhoht die Rebuild-Zahl
- `tests/test_render_cache.cpp`
  - `[render3d][cache][staticbatch]`
  - ein statischer und ein dynamischer Batch im selben Frame nutzen denselben
    Geometrie-Pool
  - `geometryPoolRebuilds` bleibt gleich, `instanceUploads` steigen

---

### 2.19 Win32-Fensterklasse nach `Terminate()`

Der Win32-Backend registrierte die Fensterklasse einmal, hat sie aber bei
`Terminate()` nicht entfernt. Ein erneutes `Init`/`CreateMainWindow()` im selben
Prozess schlug dann mit `ERROR_CLASS_ALREADY_EXISTS` (Win32-Fehler 1410) fehl.

Korrigiert in `src/backend/win32/Win32Backend.cpp`:

- `terminate()` entfernt die Fensterklasse wieder.
- `init()` faengt `ERROR_CLASS_ALREADY_EXISTS` ab und registriert erneut.

Damit laufen mehrere Fenster-Lebenszyklen in einem Prozess, was die Tests mit
mehreren `CreateMainWindow()`/`DestroyMainWindow()`-Paaren benoetigen.

---

### 2.20 Batch-Layout-Cache in Render3d

`Batch3d` traegt jetzt Identitaet und Aenderungsstand:

```cpp
u64 Batch3d::getId() const;       // eindeutige Batch-Id
u64 Batch3d::getRevision() const; // steigt bei clear() und bei jeder Instanzabgabe
```

`Render3d` cacht pro eingereichtem Batch das CPU-Layout:

```cpp
struct BatchLayout3d {
    u64 batchId;
    u64 revision;
    std::size_t instanceCount;
    std::vector<const Batch3d::Instance*> instances;
};
```

`BuildFrameData()` sammelt die Instanzen eines Batches nur, wenn Id, Revision und
Instanzanzahl unveraendert sind. Sonst wird das Layout neu aufgebaut. Der Cache
wird pro Frame auf die tatsaechlich eingereichten Batches beschraenkt.

Neue Diagnosezaehler:

```cpp
u64 Render3dStats::batchLayoutRebuilds;
u64 Render3dStats::batchLayoutCacheHits;
```

`FormatRender3dStats()` zeigt sie als `layout=` und `layoutHit=`.

Test:

- `tests/test_render_cache.cpp`
  - `[render3d][cache][batchlayout]`
  - ein unveraenderter statischer Batch trifft den Layout-Cache
  - ein neuer dynamischer Batch baut nur sein eigenes Layout neu
  - der Geometrie-Pool bleibt unveraendert

---

### 2.21 Oeffentliche GPU-Cache-Diagnose

Neue API in `include/sgl/Render3d.hpp`:

```cpp
struct MeshCacheInfo3d {
    const Mesh* mesh;
    u32 indexCount;
    i32 baseVertex;
    u64 revision;
    Aabb bounds;
};

struct MaterialCacheInfo3d {
    const Material* material;
    u64 materialId;
    u32 textureCount;
    bool bindless;
};

std::vector<MeshCacheInfo3d>     GetRender3dMeshCacheInfo();
std::vector<MaterialCacheInfo3d> GetRender3dMaterialCacheInfo();
```

Regeln:

- Die Funktionen liefern Momentaufnahmen des aktiven Kontexts, sortiert nach
  Objektadresse.
- Ohne aktiven OpenGL-Kontext ist das Ergebnis leer.
- Die Eintraege enthalten keine GL-Handles, keine VAOs/VBOs/FBOs.

Test:

- `tests/test_render_cache.cpp`
  - `[render3d][cache][info]`
  - Mesh-Eintrag zeigt `indexCount` und `revision`
  - Material-Eintrag zeigt `materialId` und Anzahl gueltiger Maps
  - ein zweiter Frame mit gleichem Batch veraendert Revision und Eintragszahl
    nicht

---

### 2.22 PrimitiveRenderer und oeffentliche Primitive-Meshes

Neue oeffentliche API in `include/sgl/Render3d.hpp`:

```cpp
enum class PrimitiveKind3d : u8 { Plane, Cube, Tetrahedron, Sphere, Cone,
                                  Cylinder, Pyramid, Torus, Knot };

const Mesh& GetPrimitiveMesh3d(PrimitiveKind3d kind, u32 arg0 = 0, u32 arg1 = 0,
                               u32 arg2 = 0, u32 arg3 = 0);
```

`GetPrimitiveMesh3d()` nutzt den internen Primitive-Cache: gleiche Argumente
ergeben dasselbe `Mesh`-Objekt, 0 bedeutet Standard-Segmentzahl. Die Rueckgabe
ist ein CPU-`Mesh` ohne GL-Handles.

Neue ECS-Komponente in `include/sgl/engine/RenderComponents.hpp`:

```cpp
struct PrimitiveRenderer {
    PrimitiveKind3d kind{PrimitiveKind3d::Cube};
    u32 arg0{0};                    // Segmente
    u32 arg1{0};                    // Ringe / zweite Segmentzahl
    std::shared_ptr<Material> material;
    bool visible{true};
};
```

`ExtractSystem` behandelt `PrimitiveRenderer` wie `MeshRenderer`:

- Dirty-Observer fur `Transform`- und `PrimitiveRenderer`-Aenderungen
- Instanz-Slots uber dieselbe Free-List
- statische Records nur bei Rebuild, dynamische Records pro Frame
- `staticCount`/`staticEntityCount` zaehlen beide Renderer-Typen

Das `3d_ecs`-Beispiel nutzt `PrimitiveRenderer` fuer den statischen Boden und
die 120 dynamischen Blocks; der Spieler bleibt ein `MeshRenderer`, um beide
Pfade zu zeigen.

Tests:

- `tests/test_primitive_renderer.cpp`
  - `[render3d][primitive]`: stabile Primitive-Meshes, Standard- vs.
    Segmentwerte
  - `[engine][extract][primitive]`: PrimitiveRenderer wird in statische und
    dynamische Records uebersetzt, Revision bleibt ohne Aenderung stabil
  - `[engine][rendersystem][primitive]`: statischer und dynamischer Batch
    enthalten die Primitive-Instanzen

---

### 2.23 AssetIds in der Extraktion

`RenderInstanceRecord` und `DrawGroup` tragen bereits `meshId`/`materialId`
(`sgl::AssetId`). `ExtractSystem` fuellt sie jetzt real:

```cpp
const AssetRegistry& extract.assetRegistry() const;
std::size_t extract.meshAssetCount() const;
std::size_t extract.materialAssetCount() const;
```

Regeln:

- Pro `Mesh*` und `Material*` gibt es genau einen Eintrag in der Registry der
  Extraktion.
- Mehrere Entitaeten mit demselben Mesh/Material teilen dieselbe AssetId.
- Die Registry ist pro `ExtractSystem` und besitzt keine Assets und keine
  GPU-Ressourcen.
- Die Namen entstehen aus `Mesh::getName()` plus Anhang; Materialien bekommen
  einen nummerierten Namen.

Damit sind die Draw-Gruppen nicht nur nach Objektzeigern, sondern auch ueber
stabile IDs identifizierbar - die Grundlage fuer AssetId-basierte GPU-Caches.

Test:

- `tests/test_extract_system.cpp`
  - `[engine][extract][assetids]`
  - gleiches Mesh/Material in statischer und dynamischer Instanz -> gleiche ID
  - anderes Mesh -> andere ID
  - Draw-Gruppen tragen dieselben IDs
  - zweite Extraktion veraendert die IDs nicht

---

### 2.24 Frame-Layout-Cache in Render3d

Der Batch-Layout-Cache (2.20) vermeidet nur das erneute Einsammeln der
Instanzen. Sortierung, Gruppierung, indirekte Kommandos und Instanzmatrizen
wurden trotzdem pro Frame neu gebaut. Das uebernimmt jetzt ein Frame-Layout-Cache:

```cpp
struct FrameLayout3d {
    u64  contentKey;      // Schluessel aus Batches, Mesh-Daten, Materialien
    u64  poolRevision;    // Geometrie-Pool-Revision beim Bau
    bool valid;

    std::vector<const Batch3d::Instance*> sorted;
    std::vector<const Mesh*>              uniqueMeshes;
    std::vector<CommandGroup>             groups;
    std::vector<MaterialRecord>           materials;
    std::vector<DrawElementsIndirectCommand> commands;
    std::vector<vec4>                     boundsMin, boundsMax;
    std::vector<u32>                      commandMaterial;
    std::vector<uvec4>                    commandInfo;
    std::vector<mat4>                     instanceMatrices;
    std::vector<u32>                      instanceCommands;
};
```

Der Schluessel (`ComputeFrameContentKey`) mischt:

- Batch-Id, Batch-Revision und Instanzanzahl jedes eingereichten Batches
- Datenfingerabdruck jedes Meshes (Zeiger und Anzahlen von Vertex-/Indexdaten)
- Zeiger und `Material::getId()` jedes Materials
- Bindless-Zustand des Geraets

Trefferbedingung: Schluessel gleich **und** `pool.revision` unveraendert. Dann
werden Sortierung, Gruppen, Kommandos und Instanzmatrizen kopiert; `EnsureMeshes`
und `MakeBinding` entfallen. Camera, Culling und Post-Processing bleiben pro
Frame aktiv, weil sie nicht Teil des Layouts sind.

Neue Zaehler:

```cpp
u64 Render3dStats::frameLayoutRebuilds;
u64 Render3dStats::frameLayoutCacheHits;
```

`FormatRender3dStats()` zeigt sie als `frame=` und `frameHit=`.

Test:

- `tests/test_render_cache.cpp`
  - `[render3d][cache][framelayout]`
  - identische Batches/Meshes/Materialien -> ein Cache-Treffer, kein Rebuild
  - neue Instanz im dynamischen Batch -> nur Frame-Layout neu, Pool unveraendert
  - Material-Aenderung ohne Batch-Aenderung -> Layout neu, Geometrie unveraendert

---

### 2.25 Inkrementeller Geometrie-Pool

Der Geometrie-Pool war bisher framegebunden: aenderte sich die Mesh-Menge, wurde
der komplette VBO/EBO neu aufgebaut. Jetzt traegt der Pool CPU-Spiegel und
Kapazitaeten:

```cpp
struct GeometryPool3d {
    std::vector<MeshVertex> vertices;   // Spiegel des VBO
    std::vector<u32>        indices;    // Spiegel des EBO
    std::size_t             vertexCapacity;
    std::size_t             indexCapacity;
    std::unordered_map<const Mesh*, GpuMesh3d> meshes;
    u64 rebuilds, appends, updates, cacheHits, revision;
};
```

`EnsureMeshes()` unterscheidet vier Faelle:

| Fall | Behandlung |
| --- | --- |
| Mesh neu | Range am Ende anhaengen (`glNamedBufferSubData`), `appends++` |
| Mesh gleich, Datenzeiger gleich | nichts tun, `cacheHits++` |
| Mesh gleich, gleiche Groesse, neue Daten | nur die Mesh-Range neu laden, `updates++` |
| Mesh gleich, andere Groesse | alte Range freigeben, neu anhaengen |

Meshes, die im aktuellen Frame nicht vorkommen, werden aus der Map entfernt, ohne
sie zu dereferenzieren (kein Haengenbleiben abgelaufener Zeiger). Ihr Pufferbereich
bleibt freier Raum. Liegt deutlich mehr toter als lebender Raum im Pool
(`groesser als 2*lebend + 4096`), wird der Pool kompakt neu aufgebaut (`rebuilds++`).
Die Kapazitaet waechst geometric (`max(gebraucht, 2*alt)`, mindestens 4096); nur dann
muss der ganze Spiegel hochgeladen werden.

Die Range eines Meshes (`baseVertex`, `firstIndex`) bleibt erhalten, solange das
Mesh im Pool lebt. Die Eintrags-`revision` aendert sich dabei nicht.

Neue Zaehler: `Render3dStats::geometryPoolAppends`, `geometryPoolUpdates`
(`append=`, `update=` in `FormatRender3dStats()`).

Test:

- `tests/test_render_cache.cpp`
  - `[render3d][cache][poolgrowth]`
  - neues Mesh -> `appends` steigt, `rebuilds` bleibt 1
  - Mesh entfernt -> kein Rebuild, `cacheHits` steigt, Pool-Eintragzahl sinkt
  - `baseVertex` und Eintrags-`revision` des statischen Meshes bleiben gleich

---

### 2.26 AssetIds bis in den GPU-Cache

`Batch3d::Instance` traegt optionale AssetIds:

```cpp
struct Batch3d::Instance {
    const Mesh*     mesh;
    mat4            transform;
    const Material* material;
    MaterialOverride overrideMaterial;
    AssetId         meshId;      // optional
    AssetId         materialId;  // optional
};

void Batch3d::addInstance(const Mesh& mesh, const mat4& transform,
                          const Material* material = nullptr,
                          AssetId meshId = {}, AssetId materialId = {});
```

`RenderSystem` gibt die IDs des `ExtractSystem` in beiden 3D-Pfaden weiter
(statischer Batch und dynamischer Batch). Der dynamische Batch wird dafuer
direkt ueber `addInstance()` gefuellt; der Sammel-Modus bleibt fuer 3D-Text
erhalten, der seine Meshes im Batch besitzt.

Im Renderer:

- `GpuMesh3d::assetId` und `GpuMaterial3d::assetId` speichern die uebergebenen IDs.
- `EnsureMeshes()` erhaelt die zu den Meshen gehorenden IDs, `EnsureMaterial()`
  die Material-ID.
- `GetRender3dMeshCacheInfo()` und `GetRender3dMaterialCacheInfo()` geben die IDs
  in `MeshCacheInfo3d::assetId` und `MaterialCacheInfo3d::assetId` zurueck.

Der Suchschluessel der Caches bleibt der Objektzeiger; die AssetIds sind die
stabile Identitaet nach aussen und der Fingerabdruck, der das Frame-Layout mit
abgrenzt. Ein Cache, der ausschliesslich nach `AssetId` sucht, ist damit
moeglich, aber noch nicht umgesetzt.

Test:

- `tests/test_render_cache.cpp`
  - `[render3d][cache][assetids]`
  - uebergebene IDs erscheinen in der Mesh- und Material-Cache-Diagnose

---

### 2.27 Draw-Gruppen der Engine und des Renderers verglichen

Der Renderer baut seine Draw-Gruppen selbst: alle Instanzen aller Batches werden
nach Mesh und Material sortiert und jede gleiche Folge wird zu einem indirekten
Kommando mit `firstIndex`/`baseVertex` des Meshes. `Render3dStats::batches`
zaehlt genau diese Gruppen.

Die Engine gruppiert in `ExtractSystem::drawGroups()` (Mesh + Material ueber
statische und dynamische Records). Damit ist die Abbildung messbar:

| Engine | Renderer |
| --- | --- |
| `extractSystem().groupCount()` | `Render3dStats::batches` |
| `DrawGroup::mesh`/`material` | `CommandGroup::mesh`/`material` |
| Instanzanzahl pro Gruppe | `DrawElementsIndirectCommand::instanceCount` |
| Mesh-Range | `MeshCacheInfo3d::baseVertex`/`vertexCount` |

Dafuer wurde `MeshCacheInfo3d::vertexCount` ergaenzt, damit die Ranges zweier
Meshes direkt verglichen werden koennen.

Test:

- `tests/test_render_cache.cpp`
  - `[engine][rendersystem][drawgroups]`
  - drei Engine-Gruppen (gleiches Mesh/Material statisch + dynamisch, anderes
    Material, anderes Mesh) ergeben drei Renderer-Gruppen
  - die Mesh-Ranges im Geometrie-Pool ueberschneiden sich nicht
  - AssetIds des `ExtractSystem` erreichen die Pool-Eintraege
  - reine Transform-Aenderung: Gruppen und Geometrie bleiben, nur Frame-Layout
    und Instanzdaten aendern sich

Hinweis: `RenderSystem::onRender()` reicht Batches nur ein. Der eigentliche
Renderlauf startet in `FrameGraph::endFrame()`, daher muessen Tests
`graph.beginFrame(...)`, `onRender(...)` und `graph.endFrame()` umschliessen,
um `GetLastRender3dStats()` auszuwerten.

---

### 2.28 AssetId-Index in Pool und Material-Cache

Der Geometrie-Pool und der Material-Cache haben jetzt einen zweiten Index, der
nach der stabilen AssetId sucht (`AssetIdHash` in `sgl/AssetRegistry.hpp`):

```cpp
struct GeometryPool3d {
    std::unordered_map<const Mesh*, GpuMesh3d> meshes;
    std::unordered_map<AssetId, const Mesh*, AssetIdHash> byAsset;
    u64 rebinds;   // neue Zaehler
};

struct Render3dDevice {
    std::unordered_map<const Material*, std::unique_ptr<GpuMaterial3d>> materials;
    std::unordered_map<AssetId, const Material*, AssetIdHash> materialAssets;
    u64 materialRebinds;
};
```

`EnsureMeshes()` prueft in dieser Reihenfolge:

1. Pool-Eintrag unter dem Meshzeiger gefunden -> Daten vergleichen.
2. Kein Zeigertreffer, aber die AssetId des Frames kennt einen Eintrag ->
   Eintrag auf den neuen Zeiger umhaengen (`rebinds++`). Die Range
   (`baseVertex`, `firstIndex`) und die Eintrags-Revision bleiben erhalten.
   Nur wenn sich die Datenzeiger unterscheiden, wird die Range neu geladen.
3. Kein Treffer -> Mesh anhaengen.

Beim Prunen bleibt ein Eintrag erhalten, wenn seine AssetId in diesem Frame
gebraucht wird, auch wenn der alte Zeiger nicht mehr lebt. Der alte Zeiger wird
dabei nie dereferenziert, nur als Schluessel benutzt.

Materialien liegen jetzt auf dem Heap (`unique_ptr<GpuMaterial3d>`). Ein
GPU-Material kann dadurch auf einen neuen Objektzeiger umziehen, ohne dass seine
Adresse wechselt: Caches, die auf `GpuMaterial3d` zeigen (Frame-Layout-Bindings),
bleiben gueltig. Ein Rebind wird nur ausgefuehrt, wenn AssetId und
`Material::getId()` zusammenpassen; sonst werden die Texturdaten neu erzeugt.
Bei gleichem Zeiger und neuer Revision wird das Heap-Objekt ** inplace**
gefuellt, statt ersetzt.

Neue Zaehler: `Render3dStats::geometryPoolRebinds`, `Render3dStats::materialRebinds`
(`rebind=`, `matRebind=` in `FormatRender3dStats()`).

Test:

- `tests/test_render_cache.cpp`
  - `[render3d][cache][assetrebind]`
  - Mesh und Material werden verschoben (neue Objekte, gleiche CPU-Daten,
    gleiche AssetIds)
  - kein Pool-Rebuild, kein Append, kein Range-Update, keine Materialtextur
  - `baseVertex`, Eintrags-Revision und `geometryPoolRevision` bleiben gleich
  - `rebinds` und `materialRebinds` steigen um eins

---

### 2.29 StaticBatch2d: Kachelplan und Farb-Raster

`StaticBatch2d` kann jetzt ganze Flaechen aus einem Kommando bauen:

```cpp
struct Tile { Rectangle source; Color tint; };

void addTile(const Texture2d& texture, Rectangle destination, Rectangle source,
             Color tint = WHITE);
void addTilemap(const Texture2d& texture, vec2 origin, vec2 tileSize,
                i32 columns, i32 rows, std::span<const Tile> tiles);
void addRaster(std::span<const Color> pixels, i32 width, i32 height, vec2 origin,
               f32 cellSize = 1.0f);
```

- `addTilemap` speichert einen Kachelplan (row-major). Ein Tile ohne Quelle wird
  uebersprungen. Die Textur muss bis zum Rendern leben, genau wie bei
  `DrawTexture`.
- `addRaster` nimmt CPU-Pixel und fasst identische Farben einer Zeile zu einem
  Rechteck zusammen; transparente Pixel entfallen. Aus 6 Pixeln koennen so 3
  Rechtecke werden.
- Beide bauen erst in `build()`; der Batch bleibt danach unveraendert, bis ein
  neuer Kommando dazukommt. `RenderSystem::staticBatch2d()` steht dafuer bereit.

Tests:

- `tests/test_static_batch2d.cpp`
  - `[render2d][staticbatch][raster]`: Laufzusammenfassung, unvollstaendige
    Pixelangaben werden ignoriert
  - `[render2d][staticbatch][tilemap]`: 3x2-Kachelplan mit einer leeren Quelle
    ergibt fuenf Kacheln (20 Vertex-, 30 Index-Eintraege)

---

### 2.30 Persistente Instanzdaten (SSBO)

Instanzmatrizen und Instanz-Kommandos wurden bisher pro Frame in den Per-Frame-
Ring geschrieben, auch wenn sich nichts geaendert hat. Der Geraet haelt sie jetzt
zusaetzlich in zwei persistenten Buffern:

```cpp
struct Render3dDevice {
    u32 persistentInstanceMatrices;
    u32 persistentInstanceCommands;
    std::size_t instanceMatrixCapacity;   // waechst geometric (min. 256 Matritzen)
    std::size_t instanceCommandCapacity;  // min. 64 Kommandos
    u64 persistentInstanceKey;            // Frame-Layout-Schluessel beim Fuellen
    u64 persistentInstanceRevision;       // Geometrie-Pool-Revision beim Fuellen
    bool persistentInstanceValid;
    u64 instanceUploadSkips;
};
```

`UploadFrameBuffers()` entscheidet pro Frame:

| Bedingung | Folge |
| --- | --- |
| Schluessel gleich, Pool-Revision gleich, Kapazitaet ausreichend | persistenter Buffer wird gebunden, kein Upload, `instanceUploadSkips++` |
| sonst | Ring-Slot wie bisher **und** persistenter Buffer wird neu gefuellt |

Der Schluessel ist der des Frame-Layouts (Batch-Id/-Revision/-Anzahl,
Mesh-Datenfingerabdruck, Mesh-AssetIds, Material-Zeiger und `Material::getId()`,
Bindless-Zustand). Die Pool-Revision ist Teil der Bedingung, weil die
Instanz-Kommandos `firstIndex`/`baseVertex` auf die Pool-Ranges zeigen.

Culling und Shader lesen die Instanzdaten unveraendert (beide SSBOs sind in
Culling- und Vertex-Shadern `readonly`), nur `VisibleIndices` und `Counters`
schreiben pro Frame. Der Ring bleibt fuer alle uebrigen Per-Frame-Daten
(Bounds, Kommandos, Materialien, sichtbare Indizes) in Benutzung.

Neuer Zaehler: `Render3dStats::instanceUploadSkips` (`uploadSkip=`).

Tests:

- `tests/test_render_cache.cpp`
  - `[render3d][cache][instancebuffer]`: identischer Batch -> Uploads bleiben
    gleich, `uploadSkip` steigt; neuer Batch -> Uploads steigen wieder
  - `[engine][rendersystem][instancecache]`: vier statische ECS-Instanzen ohne
    Aenderung -> keine neuen Instanz-Uploads; `RenderDirty` an einer Instanz ->
    Uploads steigen, danach wieder kein Upload

Damit ist das Ziel aus T07/T09 ("statische Instanzen nicht pro Frame neu
hochladen") erfuellbar, ohne die Shader umzustellen: der ganze Frame-Layout-Block
aus Instanzdaten bleibt erhalten, statt nur einzelne Slots zu aktualisieren.
Feingranulare Slot-Uploads (nur die geaenderte Instanz) sind damit noch nicht
realisiert.

---

### 2.31 GPU-Geometrie pro 2D-Batch

Der 2D-Renderer schrieb Vertex- und Index-Daten bisher pro Frame in den
Per-Frame-Ring, auch wenn sich am Batch nichts geaendert hatte. Jetzt haelt der
Geraet pro Batch eigene GPU-Puffer:

```cpp
struct Render2dDevice {
    struct GeometryCache {
        const Batch2d* batch;
        u64 revision, contentHash;
        std::size_t vertexCount, indexCount;       // geladene Daten
        std::size_t vertexCapacity, indexCapacity; // Puffergroessen
        u32 vao, vbo, ebo;
        u64 lastUse;                               // fuer die Verdraengung
    };
    std::vector<GeometryCache> geometryCache;      // max. 8 Eintraege
    u64 geometryUploads, geometryCacheHits;
};
```

Entscheidend ist der **Inhalts-Hash** (`Batch2dAccess::ContentHash`): er mischt
Vertex-Zahl, Index-Zahl, Kommando-Felder und alle Vertex-Felder einzeln. Die
Rohbytes des Vertex-Structs duerfen nicht gemischt werden, weil es Filling-Bytes
mit undefiniertem Inhalt enthaelt (erster Testversuch: identischer Batch,
unterschiedlicher Hash).

| Fall | Folge |
| --- | --- |
| Hash, Groessen und Kapazitaeten passen | VAO/Puffer bleiben, kein Upload, `geometryCacheHits++` |
| sonst | Puffer bei Bedarf verdoppeln, `glNamedBufferSubData`, `geometryUploads++`, Hash speichern |

`Batch2d` zaehlt zusaetzlich eine `m_revision` (Setter in `Batch2dAccess`,
`clear()` setzt sie zurueck) und zeigt sie nach aussen mit `getRevision()`. Die
Revision ist Diagnose; der Cache entscheidet nach dem Hash, weil ein neu gebauter
Batch mit identischem Inhalt denselben Hash liefert. Der Ring wird fuer 2D-Geometrie
nicht mehr benutzt; `vertexRing`/`indexRing` und die drei festen VAOs sind entfallen.

Neue Zaehler: `Render2dStats::geometryUploads`, `Render2dStats::geometryCacheHits`
und `FormatRender2dStats()` (`2d draw=... upload=... cache=...`).

Tests:

- `tests/test_render_cache.cpp`
  - `[render2d][cache]`: erster Frame laedt hoch, zweiter Frame desselben Batches
    trifft den Cache, geaenderter Inhalt laedt neu, anderes Batch-Objekt mit
    gleichem Inhalt bekommt einen eigenen Eintrag

---

### 2.32 Karenzzeit und Eviction im Geometrie-Pool

Bisher fiel ein Mesh sofort aus dem Pool, sobald es in einem Frame fehlte. Der
Pool fuehrt jetzt pro Eintrag `lastUse` (Frame) und entfernt Eintraege erst nach
einer Karenzzeit:

```cpp
struct GpuMesh3d   { ...; u64 lastUse; };
struct GeometryPool3d { ...; u64 evictions; u64 frame; };
struct Render3dSettings { u64 meshGraceFrames{120}; };  // 0 = sofort entfernen
```

`PrunePool()` (neue Funktion in `Render3d.cpp`) erhoelt pro Aufruf `pool.frame`,
aktualisiert `lastUse` aller lebenden Eintraege (Zeiger **oder** AssetId im Frame)
und loescht Eintraege mit `pool.frame - lastUse > meshGraceFrames`. Der Meshzeiger
wird dabei nie dereferenziert, nur als Schluessel benutzt.

`PrunePool()` laeuft an zwei Stellen:

1. in `EnsureMeshes()` vor allen Pool-Entscheidungen,
2. im Frame-Layout-Cache-Trefferpfad, weil dort `EnsureMeshes()` gar nicht laeuft
   und Eintraege sonst unbegrenzt altern wuerden.

Der AssetId-Index wird beim Eviction mit aufgeraeumt (`UnregisterPoolAsset`),
womit die offene Aufgabe "AssetId-Index bereinigen" erledigt ist. Die
Fragmentierungsregel bleibt: ist toter Raum groesser als lebender Raum + 4096,
baut `RebuildPool()` kompakt neu. Waehrend der Karenzzeit gilt der Eintrag noch
als lebend, die Range bleibt also erhalten.

Neuer Zaehler: `Render3dStats::geometryPoolEvictions` (`evict=`), neue Diagnose:
`MeshCacheInfo3d::lastUse`.

Tests:

- `tests/test_render_cache.cpp`
  - `[render3d][cache][eviction]`: `meshGraceFrames = 2` -> drei Frames ohne Mesh
    halten die Range, im vierten wird sie freigegeben (`evict=1`), das lebende Mesh
    behaelt Range und Revision, das Rueckkehrer-Mesh wird angehaengt
  - `[render3d][cache][poolgrowth]`: nutzt `meshGraceFrames = 0`, weil dort das
    sofortige Entfernen geprueft wird

---

### 2.33 Statische 2D-Formen als 3D-Mesh (T25/T26)

Neuer Header `sgl/ShapeMeshes.hpp` (in `sgl/graphics.hpp` aufgenommen) baut
statische Formen einmal auf der CPU als normales `sgl::Mesh` in der Ebene
z = 0 (Normal +Z, Tangente +X, UVs 0..1):

```cpp
Mesh BuildRectangleMesh(Rectangle, std::string_view name = "rectangle");
Mesh BuildCircleMesh(vec2 center, f32 radius, i32 segments = 32, ...);
Mesh BuildEllipseMesh(vec2 center, f32 radiusX, f32 radiusY, f32 rotationDegrees, i32 segments, ...);
Mesh BuildPolygonMesh(std::span<const vec2> outline,
                      std::span<const std::span<const vec2>> holes = {}, ...);
Mesh BuildSplineMesh(std::span<const vec2> points, f32 thickness = 1.0f,
                     bool catmullRom = false, i32 segmentsPerCurve = 32, ...);
```

- Kreis/Ellipse/Rechteck: Umrisskette gegen den Uhrzeigersinn (von +Z aus
  vorderorientiert), Dreiecke als Facher ab dem ersten Umrisspunkt. Ein Kreis mit
  `n` Segmenten hat also `n` Vertexe und `3 * (n - 2)` Indizes.
- Polygon: earcut wie im 2D-Renderer, inklusive Löchern.
- Spline: Bézier (`1 + 3n` Punkte) oder Catmull-Rom werden wie im 2D-Renderer
  mit gespiegelten Geisterpunkten geglaettet und als Maschenstreifen mit Dicke
  gebaut; die UVs folgen der Bogenlaenge (0..1), nicht den Grenzen.
- Entartete Angaben (null Breite/Radius, zu wenige Punkte, falsche Bézier-Punktzahl)
  ergeben ein leeres Mesh.

Solche Meshes koennen als Asset registriert und über `Batch3d`/ECS instanziiert
werden; der Geometrie-Pool haelt sie dann persistent auf der GPU.

Tests:

- `tests/test_shape_meshes.cpp`
  - `[shapes][meshbuilder]`: Rechteck (4/6, Flaeche 1200), Kreis-Achteck (8/18,
    Flaeche 2.828), entartete Formen leer
  - `[shapes][meshbuilder][polygon]`: Ellipse (16/42), Polygon mit Loch
    (8 Vertexe, Flaeche 12 = 16 - 4)
  - `[shapes][meshbuilder][spline]`: Bézier 8 Segmente -> 18 Vertexe/48 Indizes,
    Catmull-Rom 4 Segmente -> 18/48, UV-Endpunkte 0 und 1, ungueltige Punktzahlen leer

### 2.34 Delta-Upload auf den persistenten Instanz-SSBOs (T07/T09)

Der volle Instanzblock eines Frames wird nur dann ganz neu hochgeladen, wenn sich
sein Inhalt geaendert hat. Aendert sich nur eine Instanzmatrix, laedt nur diese
nach.

CPU-Seite:

```cpp
// Batch3d (src-Zugriff ueber detail::Batch3dAccess)
bool setInstanceTransform(std::size_t index, const mat4& transform);
```

- Vergleicht die Matrix per `memcmp` gegen die gespeicherte.
- Gibt `false` zurueck, wenn die Matrix schon gleich ist.
- Erhoeht die Batch-Revision nur bei einer echten Aenderung.

GPU-Seite in `src/gl/Render3d.cpp`:

- `Render3dDevice` fuehrt CPU-Spiegel `persistentMatrixData` und
  `persistentCommandData` der persistenten Instanz-SSBOs.
- `UploadInstanceDelta()` vergleicht den Instanzblock dieses Frames mit den
  Spiegeln und laedt die geaenderten Matrizen in zusammenhaengenden Laeufen,
  pro Lauf ein `glNamedBufferSubData`. Kommandos werden nur bei Unterschieden
  nachgeladen.
- Bedingungen fuer den Delta-Pfad: persistentes Layout gueltig, gleiche
  Instanzanzahl, identische Instanz-Kommandos, ausreichende Kapazitaeten.
  Ohne Matrixunterschiede zaehlt der Frame als `instanceUploadSkips`; ohne
  Matrizen ueberhaupt faellt der Pfad auf den Voll-Upload zurueck.
- Nach einem Delta-Upload werden `persistentInstanceKey` und
  `persistentInstanceRevision` aktualisiert, sodass der naechste unveraenderte
  Frame die komplette Wiederverwendung trifft.
- Zaehler: `Render3dStats::instanceSlotUploads`, sichtbar als `slotUpload=`.

Warum kein zweiter Instanz-Buffer fuer statische Slots:

- Die Shader lesen Instanzen weiterhin aus SSBO 1; ein Hinweis im Kommando, aus
  welchem Buffer seine Instanzen kommen, waere dafuer noetig.
- Statische und dynamische Instanzen bleiben in einem gemeinsamen Frame-Block,
  die Delta-Uploads erreichen aber dieselbe Wirkung: pro Frame nur die
  tatsaechlich geaenderten Instanzen.

Voraussetzung auf ECS-Seite:

- `ExtractSystem::rebuildStatic()` sortiert die statischen Records nach
  `record.slot`. Die Reihenfolge haengt damit nicht von der Archetyp-Reihenfolge
  ab und bleibt auch nach `RenderDirty` gleich. Ohne diese Sortierung wuerde eine
  dirty-Markierung die Instanzordnung verschieben und der Delta-Vergleich
  faelschlich viele Unterschiede melden.

### 2.35 Harte Obergrenze fuer den Geometrie-Pool

```cpp
Render3dSettings settings;
settings.meshGraceFrames = 120;   // Karenzzeit, 0 = sofort entfernen
settings.maxPoolMeshes   = 0;     // Grenze der Anzahl, 0 = unbegrenzt
settings.maxPoolBytes    = 0;     // Grenze der GPU-Bytes, 0 = unbegrenzt
```

`PrunePool()` arbeitet in drei Stufen:

1. Karenzzeit: Eintraege, deren Mesh weder als Zeiger noch ueber die AssetId im
   Frame lebt, ueberleben `meshGraceFrames` Frames.
2. Anzahlgrenze: Ueberschreitet der Pool `maxPoolMeshes`, weichen die am laengsten
   ungenutzten Eintraege (sortiert nach `lastUse`, dann Adresse).
3. Bytegrenze: Ueberschreitet die Summe der Eintragsdaten `maxPoolBytes`, weichen
   ebenfalls ungenutzte Eintraege, zuerst die am laengsten ungenutzten.

Zur Bytegrenze gehoert das Pufferverhalten:

- `ClampPoolGrowth()` begrenzt die Verdopplung der Kapazitaet an `maxPoolBytes`.
  Die Kapazitaet faellt nie unter die tatsaechlich bentigte Groesse.
- `RebuildPool()` fuehrt eine zu grosse Kapazitaet auf die Grenze zurueck, soweit
  die Daten es erlauben.
- `EnsureMeshes()` baut kompakt neu, wenn die Eintraege in die Grenze passen, der
  genutzte Bereich inklusive totem Raum aber nicht (`overCap`).
- `Render3dStats::geometryPoolBytes` (`poolBytes=`) zeigt die allokierten Bytes.

- Eintraege, die dieser Frame braucht (Meshzeiger lebt oder AssetId lebt), werden
  nie entfernt. Braucht ein Frame mehr Meshes oder mehr Bytes als die Grenzen,
  ueberschreiten die Grenzen den Pool voruebergehend.
- Beide Entfernungswege zaehlen in `Render3dStats::geometryPoolEvictions` (`evict=`).
- Der AssetId-Index (`GeometryPool3d::byAsset`) wird bei jeder Entfernung ueber
  `UnregisterPoolAsset()` mit aufgeraeumt.

Tests:

- `tests/test_render_cache.cpp`
  - `[render3d][cache][poolcap]`: Anzahlgrenze verdraengt trotz Karenzzeit,
    Frame-Eintraege bleiben, Grenze wird bei Bedarf ueberschritten.
  - `[render3d][cache][poolbytes]`: Wachstum bleibt bei der Bytegrenze stehen, zwei
    Meshes ueberschreiten sie voruebergehend, nach Wegfall des zweiten Meshes weicht
    es der Grenze und der tote Raum wird per Compaction zurueckgewonnen.

### 2.36 ECS-Formen: `ShapeRenderer` und `ShapeMeshCache3d` (T25/T26, ECS-Pfad)

Beschreibung und Mesh:

- `ShapeKind3d` und `ShapeDescription` in `sgl/ShapeMeshes.hpp` sind reine
  CPU-Daten mit `operator==`. Sie sind der Schluessel des Form-Mesh-Caches:
  gleiche Beschreibung, gleiches Mesh.
- `BuildShapeMesh3d(const ShapeDescription&)` dispatcht auf die Builder aus
  2.33.
- `ShapeMeshCache3d` (in `sgl/Render3d.hpp`) haelt die Meshes als
  `shared_ptr<Mesh>`, CPU-seitig, ohne GL-Handles. Der Hash mischt die Felder
  einzeln, weil Filling-Bytes der Structs undefiniert sind.

ECS-Komponente:

```cpp
entity.set<engine::ShapeRenderer>(
    engine::ShapeRenderer::rectangle(Rectangle{-1, -1, 2, 2}, material));
entity.add<engine::StaticRender>();
```

- Fabriken: `rectangle`, `circle`, `ellipse`, `polygon`, `spline`.
- Das Material ist optional. Ohne Material bleibt `record.material` null und die
  Draw-Gruppe nutzt das Standardmaterial des Renderers.
- Die Komponente enthaelt kein Mesh und keine GL-Referenz.

`ExtractSystem`:

- `makeShapeRecord()` holt das Mesh aus `m_shapeCache`, registriert Mesh- und
  Material-AssetId und uebernimmt den Slot der `RenderInstance`-Komponente.
- Observer: `ShapeRendererRenderDirty` (OnSet) und `TransformShapeDirty`
  (Transform OnSet, mit `ShapeRenderer`).
- `ensureSlots()` verwaltet `RenderInstance`-Slots fuer Formen wie fuer Meshes.
- Statische Formen laufen ueber `rebuildStatic()`, dynamische pro Frame ueber
  `m_dynamic`.
- Diagnose: `shapeMeshCacheSize()` und `staticEntityCount()`.
- Wichtig: `onExtract()` zaehlt die statischen Entities jetzt ueber
  `MeshRenderer`, `PrimitiveRenderer` **und** `ShapeRenderer`. Fehlte der letzte
  Term, haette eine Szene nur Formen der Rebuild-Bedingung `count != bekannt`
  jeden Frame ausgeloesst.

Der Geometrie-Pool behandelt Form-Meshes wie normale Meshes: identische
Beschreibung liefert denselben Meshzeiger, also eine Range, und die Karenzzeit
und die Obergrenze gelten ebenfalls.

Tests:

- `tests/test_shape_renderer.cpp`
  - `[engine][extract][shapes]`: drei Beschreibungen, drei Cache-Eintraege; zwei
    Entities mit gleicher Beschreibung teilen dasselbe Mesh; Revision und
    Mesh-Zeiger bleiben ohne Aenderung; neue Form ergaenzt einen Eintrag, ohne
    das bestehende Rechteck-Mesh zu ersetzen; ohne Material bleibt die Instanz
    ohne Material.
  - `[engine][rendersystem][shapes]`: Formen laufen ueber den Geometrie-Pool;
    unveraenderte Frames laden keine Geometrie und keine Instanzen neu
    (`instanceUploadSkips`); eine geaenderte Form ergaenzt eine Pool-Range ohne
    Pool-Rebuild; eine Transform-Aenderung loest genau einen Slot-Upload aus.

### 2.37 Draw-Bereiche des Frames als Diagnose (T08/T09)

Der Renderer legt jede Draw-Gruppe auf drei Bereiche: die Index-Range und die
Vertex-Range des Meshes im Geometrie-Pool und den Instanzbereich des Frames. Diese
Bereiche sind jetzt oeffentlich ablesbar:

```cpp
struct DrawRangeInfo3d {
    const Mesh*      mesh;
    const Material*  material;
    AssetId          meshId;
    AssetId          materialId;

    u32              firstIndex;   // Range im Index-Puffer des Pools
    u32              indexCount;
    i32              baseVertex;   // Range im Vertex-Puffer des Pools

    u32              instanceOffset; // Bereich der Instanzmatrizen dieses Frames
    u32              instanceCount;
};

std::vector<DrawRangeInfo3d> GetRender3dDrawRanges();
```

- `RecordDrawRanges()` fuellt die Bereiche am Ende von `BuildFrameData()` - im
  Neuaufbau und im Frame-Layout-Trefferpfad, damit die Diagnose in beiden Faellen
  die tatsaechlich gezeichneten Bereiche zeigt.
- Die Eintraege erscheinen in Draw-Reihenfolge. Ihre Instanzbereiche decken den
  Instanzblock lueckenlos ab: aufsteigend sortiert beginnt der erste bei 0 und jeder
  folgende setzt sich an das Ende des vorherigen an.
- Mehrere Gruppen mit demselben Mesh (unterschiedliche Materialien) teilen
  `firstIndex`, `indexCount` und `baseVertex` und unterscheiden sich nur in ihrem
  Instanzbereich.
- `meshId` kommt aus dem Pool-Eintrag, `materialId` aus dem GPU-Material der
  Bindung.

Wichtige Erkenntnis ueber den Frame-Layout-Cache:

- Der Schluessel enthaelt `Batch3d::getId()`, `getRevision()` und die Instanzanzahl
  jedes eingereichten Batches. Ein Batch, der pro Frame neu gebaut wird (der
  dynamische Pfad von `RenderSystem`), erhoht die Revision und erzwingt damit einen
  Frame-Layout-Neuaufbau, auch wenn die Daten identisch sind.
- Frame-Layout-Treffer gibt es bei persistenten Batches: der statische 3D-Batch und
  direkt eingereichte, unveraenderte Batches.
- Ein Test mit dynamischen Instanzen darf also keinen Frame-Layout-Treffer
  erwarten; ein Test mit einem persistenten Batch muss einen liefern.

Tests:

- `tests/test_render_cache.cpp`
  - `[render3d][cache][drawranges]`: Engine-Gruppen (Mesh/Material) treffen genau
    die GPU-Bereiche; Instanzbereiche lueckenlos; Ranges stimmen mit
    `GetRender3dMeshCacheInfo()` ueberein; AssetIds gesetzt; unveraenderte Frames
    liefern identische Bereiche.
  - `[render3d][cache][drawranges][hit]`: persistenter Batch trifft das
    Frame-Layout und meldet dieselben Bereiche.

### 2.38 Gruppen-Hinweise: die Engine-Gruppierung gilt im Renderer

Die Extraktion teilt Instanzen in Draw-Gruppen (Mesh und Material). Dieser
Gruppierungsentschluss wird jetzt bis in den Renderer durchgereicht:

```cpp
// sgl/Render3d.hpp
inline constexpr u32 kNoDrawGroup3d = 0xFFFFFFFFu;

batch.addInstance(mesh, transform, &material, meshId, materialId, /*group=*/3u);

// sgl/engine/RenderInstance.hpp
struct RenderInstanceRecord { u32 group{kNoDrawGroup}; };
struct DrawGroup          { u32 group{kNoDrawGroup}; };
struct DrawGroupKey { const Mesh* mesh; const Material* material; };
```

`ExtractSystem` fuehrt eine Gruppen-Registry (`DrawGroupKey -> GroupEntry`):

- `groupIndexFor(mesh, material)` vergibt pro Kombination eine Nummer.
- Die Nummer ist **stabil**: eine neue Kombination bekommt eine neue Nummer am Ende,
  eine bestehende behaelt ihre. Hinweise der statischen Szene verschieben sich
  nicht, wenn eine dynamische Gruppe hinzukommt.
- Hinweise, die zwei Frames lang nicht benutzt wurden, entfernt
  `pruneGroupIndices()`. Eine wiederkehrende Kombination bekommt dann eine neue
  Nummer; das betrifft nur dynamische Gruppen, statische sind in jedem Frame
  vertreten.
- `assignGroupIndices()` schreibt den Hinweis in alle Records. Aendert sich der
  Hinweis einer statischen Instanz, steigt `staticRevision()`: der Renderer baut
  dann seinen persistenten Batch neu.
- `groupHintCount()` zaehlt die Hinweise, die gerade in Verwendung stehen.

Der Renderer (`BuildFrameData()`):

- Haben alle Instanzen eines Frames einen Hinweis, ist die **Hinweisreihenfolge**
  die Draw-Reihenfolge. Der Renderer sortiert dann nicht mehr nach Objektadresse.
- Instanzen ohne Hinweis (direkt eingereichte Batches) folgen danach in kanonischer
  Zeigerreihenfolge.
- Eine Draw-Gruppe endet an jeder Gruppen- **und** an jeder Mesh-/Materialgrenze.
  Dasselbe Mesh mit zwei Hinweisen sind zwei Draw-Calls auf dieselbe Geometrie-Range.
- `CommandGroup::group` und `DrawRangeInfo3d::group` tragen den Hinweis, damit die
  Engine-Gruppen den GPU-Bereichen direkt zugeordnet werden koennen.

Hinweis: Die *Reihenfolge* der Gruppen auf der GPU folgt den Hinweisen
(Entstehungsreihenfolge), nicht der Zeigersortierung der Engine. Die *Zuordnung*
Instanz -> Gruppe ist identisch, und sie ist stabil ueber Frames.

Tests:

- `tests/test_render_cache.cpp`
  - `[render3d][cache][grouphint]`: Hinweise entscheiden die Reihenfolge (auch gegen
    die Objektadresse), Hinweise vertauschen kehren die Reihenfolge um, gleiche
    Geometrie-Range bei gleichem Mesh, Instanzen ohne Hinweis folgen danach.
  - `[engine][rendersystem][grouphint]`: jede Engine-Gruppe trifft genau einen
    Draw-Bereich mit demselben Hinweis, Mesh/Material/Instanzanzahl und AssetId;
    eine neue dynamische Gruppe verschiebt keine bestehende Gruppe und baut den
    persistenten Batch nicht neu; eine Transform-Aenderung beruhrt Hinweise und
    persistenten Batch nicht.

### 2.39 Bytegrenze fuer die persistenten Instanzpuffer

```cpp
Render3dSettings settings;
settings.maxInstanceBytes = 0;   // GPU-Bytes der Instanz-SSBOs, 0 = unbegrenzt
```

- `ClampInstanceCapacity()` begrenzt die Kapazitaet der persistenten
  Instanzmatrizen und Instanzkommandos an der Grenze. Die Grenze gilt fuer beide
  Puffer zusammen, deshalb geht der Bedarf des anderen Puffers in die Rechnung ein.
- Die Kapazitaet faellt nie unter die tatsaechlich bentigte Anzahl: braucht ein
  Frame mehr, ueberschreiten die Puffer die Grenze voruebergehend.
- `EnsurePersistentInstanceBuffers()` gibt ueberschuessige Kapazitaet zurueck, sobald
  die Frame-Daten sie nicht mehr brauchen.
- `Render3dStats::instanceBytes` (`instBytes=`) zeigt die allokierten Bytes.

Test `[render3d][cache][instancebytes]`: 300 Instanzen ueberschreiten eine Grenze von
4096 Bytes, weil der Frame sie braucht; ein Frame mit zwei Instanzen bringt die
Kapazitaet zurueck unter die Grenze, und ein unveraendertes Frame haelt sie.

### 2.40 Regressionstests der Zeichen-API (T36)

`tests/test_draw_api.cpp` spielt die komplette Zeichen-API headless durch und
prueft dabei vor allem das Verhalten an den Raendern:

- 2D: entartete Rechtecke, Kreise, Ellipsen, abgerundete Rechtecke, Polygone ohne
  Punkt, mit einem Punkt, mit identischen Punkten, Linien ohne Dicke, Polylinien
  und Splines mit zu wenigen Punkten, Text ohne Inhalt oder Groesse, Texturen mit
  Quelle ausserhalb der Textur und mit null Groesse.
- 3D: Meshes ohne Geometrie, ohne Indizes, ohne Vertexdaten, leerer Text, Text mit
  Groesse null, Primitive mit Segmentzahl 1, Instanzen mit Null-Skalierung.
- Leere Frames: Frames ohne eingereichte Batches und Batches nach `clear()`.

Kein Aufruf darf abbrechen. Die Statistik muss zum Eingereichten passen:

- 2D: `commands`, `vertices` und `indices` entsprechen genau dem Batch;
  `drawCalls` und `batches` bleiben dahinter, weil Flaechen, Linien und Text eigene
  Gruppen bilden.
- 3D: Instanzen ohne Geometrie erreichen den Frame nicht. `BuildFrameData()`
  ueberspringt Meshes ohne Vertex- oder Indexdaten, `stats.instances` zaehlt nur
  zeichenbare Instanzen, und `stats.visible == stats.instances` ohne Culling.
- Primitive: die Builder begrenzen Segmentzahlen nach unten (`std::max(segments,
  3u)`), deshalb kommt immer ein Mesh mit Geometrie heraus.

Der Test hat zwei Luecken in der Statistik aufgedeckt, die jetzt geschlossen sind:

1. **Ein leerer 3D-Frame meldet seinen eigenen Zustand.**
   `Render3d::endFrame()` hat `RenderFrame()` uebersprungen, wenn keine Batch
   eingereicht wurde und kein Sky aktiv ist. Statistik und Draw-Bereiche des
   vorherigen Frames blieben stehen und wurden als Ergebnis des leeren Frames
   ausgegeben. Jetzt setzt `endFrame()` in diesem Fall `m_stats` auf null und
   leert `device->lastDrawRanges`. Damit beschreibt `GetLastRender3dStats()` und
   `GetRender3dDrawRanges()` immer den Frame, der gerade geendet hat. Der 2D-Pfad
   machte das bereits richtig (`Render2d::end()` setzt `m_stats = {}`).
2. **Der 2D-GPU-Timer gilt pro Kontext.**
   Der `GpuTimer` des 2D-Pfads war ein `thread_local` Objekt. Seine Query-Namen
   gehoeren aber zum Kontext, in dem sie erzeugt wurden. Nach
   `DestroyMainWindow()` und einem neuen Fenster bediente sich der naechste Kontext
   an laengst ungueltigen Query-Namen: `GL_INVALID_OPERATION`
   ("Query name must be generated before use", "Query object not found"), im
   vollen Testlauf 56 Meldungen. Der Timer ist jetzt Mitglied von
   `Render2dDevice` (`frameTimer`) und damit an denselben Lebenszyklus gebunden wie
   Shader und Geometrie-Caches. Der 3D-Pfad hielt ihn schon immer im Geraet.
   Nach der Umstellung meldet der volle Testlauf keine Query-Fehler mehr.

Tests:

- `tests/test_draw_api.cpp`
  - `[drawapi][2d]`, `[drawapi][3d]`, `[drawapi][empty]`

---

### 2.41 Linienstil in der oeffentlichen API (T19, T20)

`include/sgl/LineStyle.hpp` beschreibt dicke Linien vollstaendig auf der CPU:

```cpp
enum class LineCap  : u8 { Butt, Square, Round };
enum class LineJoin : u8 { Miter, Bevel, Round };

struct LineStyle {
    f32      width{1.0f};       // 2D-Einheiten, <= 1 bleibt GL_LINES
    LineCap  cap{LineCap::Butt};
    LineJoin join{LineJoin::Miter};
    f32      miterLimit{4.0f};  // ab diesem Verhaeltnis wird Miter zum Bevel
    bool     dashed{false};
    f32      dashLength{8.0f};
    f32      gapLength{4.0f};
};
```

`LineStyle` ist in `sgl/Render2d.hpp`, `sgl/StaticBatch2d.hpp` und
`sgl/ShapeMeshes.hpp` erreichbar und damit bei allen drei Linienpfaden.

Zwei Regeln halten die API einfach:

1. **Breite <= 1 bleibt `GL_LINES`.** Duenne Linien bekommen keine Masche, keine
   Joins und keine Caps; sie verhalten sich exakt wie vor der Einfuehrung des
   Stils. Erst ab Breite > 1 wird der Linienzug als Dreiecksstreifen expandiert.
2. **Der `LineStyle`-Parameter hat nie einen Standardwert.** Die bestehenden
   Ueberladungen mit `f32 thickness` bleiben erhalten, z. B.
   `DrawLine(from, to, color)`, `DrawLine(from, to, thickness, color)` und
   `DrawLine(from, to, style, color)`. Ein Standardwert fuer `LineStyle` machte
   dreistellige Aufrufe mehrdeutig.

Ueberladungen mit `LineStyle` gibt es fuer `DrawLine`, `DrawPolyline`,
`DrawBezierSpline`, `DrawCatmullRomSpline`, `DrawRectangleLines`,
`DrawCircleLines`, `DrawEllipseLines`, `DrawTriangleLines`, `DrawPolygonLines`
und `DrawRectangleRoundedLines`.

Kantenglaettung kommt aus MSAA (`WindowHints::samples`,
`Render3dSettings::msaaSamples`). Ein Distanz-Shader fuer Linien ist bewusst
nicht vorgesehen, solange die 2D-Geometrie ohne Distanzattribut auskommt.

### 2.42 Gemeinsame Strich-Tessellation (`sgl::detail`)

Die Tessellation dicker Linien war zuerst Teil von `src/gl/Render2d.cpp`. Jetzt
steht sie in einem eigenen internen Modul, das der dynamische 2D-Pfad und die
statischen Form-Meshes gemeinsam nutzen:

- `src/gl/StrokeTessellate.hpp`
  - `struct StrokeGeometry { std::vector<vec2> positions; std::vector<u32> indices; }`
  - `void TessellateStroke(std::span<const vec2> points, bool closed, const LineStyle&, StrokeGeometry&)`
  - `bool IsThinStroke(const LineStyle&)`  (Breite <= 1)
  - `LineStyle WithWidth(const LineStyle&, f32 width)`
- `src/gl/StrokeTessellate.cpp` (neu in `cmake/sgl_sources.cmake`)

Vorgehen in `TessellateStroke()`:

1. **Pfad bereinigen** (`BuildPath`): aufeinanderfolgende Duplikate und, bei
   `closed`, der wiederholte Schlusspunkt fallen weg. Zwei identische Punkte
   ergeben einen leeren Linienzug.
2. **Stuetzpunkte berechnen** (`StrokePoint`): pro Punkt die Aussenseite des
   eingehenden Segments, die des ausgehenden und die Innenseite.
   - Gerade Fortsetzung: eine Aussenseite, keine Joinkante.
   - Miter: Winkelhalbierende, Abstand `half / cos(halber Wendewinkel)`;
     uebersteigt der Abstand `miterLimit * half`, wird aus dem Miter ein Bevel.
   - Bevel und Round: die Aussenseite bleibt geteilt (`splitOuter`), die
     Joinkante entsteht erst im dritten Schritt.
   - Kehre (Wendewinkel ~ 180 Grad): die Normalen zeigen gegeneinander, ein
     Spitzwinkel existiert nicht; die Aussenseiten bleiben getrennt.
   - Offene Enden: Cap. `Square` verschiebt den Endpunkt um die halbe Breite,
     `Round` merkt einen Halbkreis vor, `Butt` schneidet gerade ab.
3. **Segmente als Streifen**: vier Eckpunkte pro Segment, zwei Dreiecke. Die
   gemeinsamen Kanten sind die Joinkanten, deshalb schliessen die Joins
   nahtlos an.
4. **Joins**: Bevel als ein Dreieck zwischen den beiden Aussenseiten und der
   Innenseite; Round als Kreisbogen um den Stuetzpunkt, gefaechert von der
   Innenseite. Die Bogenrichtung folgt dem Vorzeichen des Kreuzprodukts, damit
   der Bogen nach aussen zeigt. Segmentzahl aus `RoundArcSegments()`, maximal
   15 Grad pro Segment (`kRoundJoinStep`), begrenzt auf 32.
5. **Caps**: Halbkreis um den Endpunkt, von der Seitennormalen durch die
   Rueckseite zur Innenseite.
6. **Strichmuster** (`AppendDashedStroke`): der Zug wird nach Bogenlaenge in
   Striche und Lücken geschnitten; jeder Strich wird als eigener
   Dreiecksstreifen mit denselben Cap/Join-Regeln gebaut. Laeuft ein Strich ueber
   den Nahtpunkt einer geschlossenen Polylinie, fuelt ihn die Naht zusammen.
   `gapLength <= 0` faellt auf einen durchgehenden Strich zurueck.

`src/gl/Render2d.cpp` ruft den Tessellator pro dickem Linienzug und uebernimmt
die Dreiecke in den aktiven Batch (`AddThickStroke` mit einem Datei-Scratch
`g_strokeGeometry`). Die duenne `GL_LINES`-Behandlung und die
Kommando-Bereiche bleiben im 2D-Renderer.

### 2.43 Statische Linien als 3D-Mesh (T18–T26)

Linien sind jetzt auch statische Formen im 3D-Pool, also persistent in der GPU
und per Instanz vervielfaeltigbar:

- `BuildLineMesh(from, to, style, name)`
- `BuildPolylineMesh(points, style, closed, name)`
- `BuildSplineStrokeMesh(points, style, catmullRom, segmentsPerCurve, name)`
  - dieselbe Kurve wie `BuildSplineMesh`, aber als expandierter Linienzug statt
    als Band mit Bogenlaengen-UVs

`ShapeDescription` hat dafuer `f32 thickness` verloren und dafuer
`LineStyle style`, `bool closed` und `bool stroked` bekommen;
`ShapeKind3d` kennt `Line` und `Polyline`. `BuildShapeMesh3d()` uebersetzt die
Beschreibungen, `ShapeMeshCache3d::KeyHash` mischt die Stilfelder einzeln
(`width`, `miterLimit`, `dashLength`, `gapLength`, `cap`, `join`, `dashed`,
`closed`, `stroked`), damit zwei Beschreibungen mit gleichem Umriss aber
unterschiedlichem Stil nicht im selben Mesh landen.

ECS-Fabriken in `engine::ShapeRenderer`:

- `line(from, to, style, material)` - Levelgrenze, Strasse, Gizmo
- `polyline(points, style, closed, material)` - Umriss eines Gebaeudes
- `splineStroke(points, style, catmullRom, segments, material)` - Kurve mit
  Cap, Join und Strichmuster

Die Meshes liegen in der Ebene `z = 0` (Normal `+Z`) und laufen ueber
`ExtractSystem::makeShapeRecord()`, den Form-Mesh-Cache und den Geometrie-Pool
wie jede andere Form: gleiche Beschreibung, gleiche Pool-Range, eine Draw-Gruppe
pro Mesh/Material-Paar.

### 2.44 Statische 2D-Linien mit Stil

`StaticBatch2d` speichert pro Kommando jetzt den `LineStyle` statt einer
Breite:

- `addLine(from, to, color, style)`
- `addPolyline(points, color, style)`
- `addPolygonOutline(points, color, style)` (zusaetzlich zur Variante mit
  Dicke), neuer `Command::Type::PolygonOutline`

Die Wiedergabe erfolgt ueber dieselben oeffentlichen `Draw*`-Funktionen,
daher gilt fuer statische und dynamische 2D-Linien dieselbe Tessellation.

### 2.45 Primitive, Formen und Meshes in getrennten Draw-Gruppen (T27–T30)

Der Plan sieht fuer Primitive, Formen, Textur und Text eigene Batches vor. Der
Renderer setzt das nicht als eigene Batch-Klassen um, sondern ueber die
Draw-Gruppen: eine Gruppe endet an jeder Mesh- **und** Materialgrenze, und die
Reihenfolge der Gruppen kommt aus den stabilen Hinweisen der Extraktion.
`[engine][rendersystem][batchsplit]` macht das messbar:

- eine Szene mit zwei Wuerfeln (`PrimitiveRenderer`), einer Kugel mit eigener
  Segmentzahl, einem Rechteck, einer geschlossenen Polylinie und einem eigenen
  Mesh-Asset
- sechs Instanzen ergeben genau funf Draw-Bereiche und funf Pool-Meshes:
  `Cube`, `Sphere`, `rectangle`, `polyline`, `custom triangle`
- beide Wuerfel teilen sich das Primitive-Cache-Mesh
  (`range.mesh == &GetPrimitiveMesh3d(PrimitiveKind3d::Cube)`), ihre
  Instanzen liegen in einer Gruppe mit `instanceCount == 2`
- die Kugel trifft genau das Mesh ihrer Segmentzahl
  (`GetPrimitiveMesh3d(Sphere, 12, 6)`), die Polylinien-Range entspricht genau
  der Indexzahl des Form-Meshes
- `ExtractSystem::groupCount()` ist gleich der Anzahl der GPU-Bereiche: Engine-
  Gruppen und Renderer-Gruppen sind deckungsgleich
- der unveraenderte zweite Frame trifft den Frame-Layout-Cache und laesst den
  Geometrie-Pool ganz unberuehrt (`frameLayoutCacheHits`, keine Appends, keine
  Rebuilds)

Erkenntnis: der Frame-Layout-Treffer umgeht `EnsureMeshes()` vollstaendig. Ein
Frame, der das Layout wiederverwendet, zaehlt deshalb keine
`geometryPoolCacheHits` - der Pool wird in diesem Frame gar nicht besucht.
Tests, die einen unveraenderten Frame pruefen, muessen den
Frame-Layout-Treffer pruefen, nicht die Pool-Treffer.

Eine eigene `PrimitiveBatch3d`-Klasse ist damit nicht noetig: Primitive, Formen
und Meshes unterscheiden sich bereits in ihrem Mesh, und das allein trennt ihre
Draw-Calls. Was fehlt, ist eine sichtbare Kennzeichnung der Inhaltart pro Gruppe
(Primitive, Form, Text, Textur), falls die Sortierung jemals innerhalb derselben
Mesh-/Material-Kombination nach Inhaltart unterscheiden soll.

### 2.46 Beispiele mit Linienstil und statischen Linien-Meshes

`examples/2d/2d_ecs.cpp` nutzt den Linienstil im statischen 2D-Batch:

- Gratlinie mit `LineJoin::Round` und Breite 4
- Weglinie als gestrichelter Zug (`LineCap::Round`, `dashLength`/`gapLength`)
- Polygon-Umriss als eigenes Kommando (`addPolygonOutline`)

`examples/3d/3d_ecs.cpp` zeichnet Levelgrenzen als statische Linien-Meshes:

- geschlossene Polylinie als Levelrand (`LineJoin::Round`)
- zwei identische Linien mit Strichmuster als Leitlinien (ein Mesh, eine
  Pool-Range, zwei Instanzen)
- Catmull-Rom-Kurve als `splineStroke` mit Cap und Join statt als Band

Damit laeuft in beiden Beispielen derselbe Mechanismus wie in den Tests:
dieselbe Tessellation, im 2D als Kommando, im 3D als Form-Beschreibung,
Form-Mesh-Cache, Geometrie-Pool, Gruppen-Hinweis und Instanz.

### 2.47 Geplanter Compaction-Zeitpunkt des Geometrie-Pools (T04, T05)

Der Pool wurde bisher nur verdichtet, wenn die Fragmentierungsregel oder die
Bytegrenze anschlug. Der Szenenwechsel-Dauerlauf (`[render3d][cache][churn]`)
zeigt: bei kleinem Pool passiert das nie, toter Raum bleibt stehen.

- `Render3dSettings::poolCompactionFrames` (Standard 240 Frames, 0 = aus):
  Intervall fuer den gezielten Compaction-Zeitpunkt.
- `GeometryPool3d::compactions` zaehlt diese Neuaufbauten, `lastCompaction`
  merkt sich ihren Frame, damit das Intervall nicht pro Frame neu beginnt.
- `EnsureMeshes()` prueft nach Karenzzeit und harten Grenzen zusaetzlich:
  Intervall um, toter Raum mindestens ein Viertel des lebenden Inhalts, und
  mindestens 256 Vertex- oder 512 Index-Elemente tot. Dann `RebuildPool()`.
- `RebuildPool()` gibt Kapazitaet zurueck: liegt `vertexCapacity` oder
  `indexCapacity` mehr als das Doppelte ueber dem kompakten Inhalt (plus 1024
  Elemente Headroom), sinkt sie auf Inhalt plus Headroom. Vorher blieb die
  Kapazitaet auf dem Hochstand der grussten Szene stehen.
- Statistik: `Render3dStats::geometryPoolCompactions`, `compact=` in
  `FormatRender3dStats()`.
- Test `[render3d][cache][compaction]`: Phase A (Intervall 0) laesst den Pool ueber
  32 Frames wachsen - ein Neuaufbau, viele Anhaengungen, kein Compaction. Phase B
  (Intervall 8) verdichtet regelmaessig, jeder Neuaufbau ist ein
  Intervall-Compaction, und die Kapazitaet bleibt deutlich unter der von Phase A.

### 2.48 T34/T35/T36 mit geladenen Assets

`tests/test_draw_assets.cpp` spielt die persistenten Pfade mit echten Assets:

- `[drawapi][assets][model]`: `character.glb` in einem persistenten `Batch3d`.
  Frame 1: ein Pool-Neuaufbau, keine Cache-Treffer. Frames 2-4: keine Rebuilds,
  keine Anhaengungen, keine Updates, dafuer `frameLayoutCacheHits` (der
  Frame-Layout-Treffer umgeht `EnsureMeshes()`). `geometryPoolMeshes` ist genau
  die Anzahl der Modell-Meshes, und jeder Draw-Bereich liegt auf genau einem
  Modell-Mesh.
- `[drawapi][assets][model][ecs]`: `zombie.fbx` mit mehreren Meshes, zwei
  statische ECS-Instanzen pro Modell-Mesh. Acht Instanzen, aber nur so viele
  Pool-Meshes wie das Modell Meshes hat: der Pool waechst pro Geometrie, nicht
  pro Instanz. Der dynamische Batch bleibt leer.
- `[drawapi][assets][text3d]`: 3D-Text aus der eingebetteten Schrift. Derselbe
  Text an zwei Entities: ein Text-Mesh-Cache-Eintrag, zwei Instanzen, ein
  Pool-Mesh. Ein geaenderter Text haengt genau ein Mesh an, ohne Pool-Neuaufbau;
  entfaellt die Entity, wird das Mesh nach der Karenzzeit entfernt
  (`geometryPoolEvictions`).
- Model-Assets werden ueber `SGL_TEST_MODEL_RESOURCES` geladen; fehlt das Asset,
  ueberspringt der Test.

### 2.49 Statischer 3D-Text im persistenten Batch

`Text3d` mit `StaticRender` laeuft wie eine statische Mesh-Instanz:

- `RenderSystem::collectStaticText3d()` sammelt die statischen Texte vor
  `rebuildStaticBatch3d()` und haelt die Meshes des Text-Caches per `shared_ptr`,
  damit der persistente Batch gueltige Zeiger traegt.
- Die Signatur aus Mesh-, Material- und Gruppenwert, Transform-Komponenten und
  Anzahl entscheidet mit `staticRevision()` und Kamera ueber den Neuaufbau des
  Batches.
- `rebuildStaticBatch3d()` fuellt eine gemeinsame Record-/Key-Liste aus
  ECS-Records und Textinstanzen und sortiert sie zusammen: gleiche
  Instanzplaetze, gleiche Delta-Uploads, gleiche Gruppenreihenfolge.
- `collectText3d()` uebernimmt nur noch Texte ohne `StaticRender`.
- Test `[engine][rendersystem][text3d][static]`: statischer Text im
  `staticBatch3d()`, dynamischer im `getBatch3d()`, drei unveraenderte Frames ohne
  Rebuild, ein geaenderter Text mit genau einem Rebuild.
- `examples/3d/3d_ecs.cpp`: der 3D-Text traegt `StaticRender`.

### 2.50 Frame-Einstellungen erreichen die Engine

`RenderSystem::onRender()` uebernimmt zuerst `graph.getSettings()` und fuellt
danach Kamera und Lichter aus der Szene. Vorher ersetzte `m_settings` die
Einstellungen des Frames vollstaendig, und Pool-Werte aus
`graph.beginFrame(settings)` (`meshGraceFrames`, `maxPoolMeshes`, `maxPoolBytes`,
`poolCompactionFrames`) galten nur fuer direkt eingereichte Batches. Der
Asset-Text-Test nutzt das, um die Karenzzeit auf 0 zu setzen.

### 2.51 Inhaltart pro Draw-Gruppe (T27–T30)

`include/sgl/RenderContent.hpp` fuehrt `RenderContentKind` ein: `Unknown`,
`Primitive`, `Shape`, `MeshAsset`, `Text`.

- Engine: `RenderInstanceRecord::kind` und `DrawGroup::kind`.
  `ExtractSystem` setzt `MeshAsset` (MeshRenderer), `Primitive`
  (PrimitiveRenderer) und `Shape` (ShapeRenderer, also auch Linien und Splines);
  `RenderSystem` setzt `Text` fuer statischen und dynamischen 3D-Text.
- Renderer: `Batch3d::Instance::kind`, `addInstance(..., group, kind)`,
  `CommandGroup::kind` und `DrawRangeInfo3d::contentKind`.
- `ComputeFrameContentKey()` mischt die Inhalte pro Batch: eine geaenderte
  Inhaltart verwirft das gecachte Frame-Layout, sonst bliebe die Diagnose falsch.
- Tests: `[engine][rendersystem][contentkind]` (drei Engine-Gruppen mit
  Primitive/Form/MeshAsset, vier GPU-Bereiche inklusive Text),
  `[drawapi][kind]` (direkte Instanzen, ohne Hinweis `Unknown`) und
  `[engine][rendersystem][batchsplit]` prueft den Inhalt jeder Gruppe.

### 2.52 Kachelebene als ein persistentes Mesh (T27–T30)

Ein Kachelplan war bisher eine Serie von 2D-Kommandos: `StaticBatch2d::addTilemap`
baut pro Frame und pro Kachel ein Kommando. Auf dem persistenten Pfad ist eine
Ebene jetzt ein Mesh mit eigenen UVs pro Kachel.

- `ShapeKind3d::Tilemap` und `ShapeTile` (`destination`, `uvMin`, `uvMax`) in
  `sgl/ShapeMeshes.hpp`; `ShapeDescription::tiles` ist Teil von
  `operator==` und des Form-Hashes, gleiche Kacheln sind also dieselbe
  Beschreibung.
- `BuildTilemapMesh(tiles)`: vier Vertexe und sechs Indizes pro Kachel, die
  Kachel-UVs bleiben die Quellen-UVs (`FinishMesh(..., rewriteUv = false)`),
  Kacheln ohne Flaeche entfallen.
- `MakeShapeTiles(origin, tileSize, columns, rows, sources, textureSize)`
  uebersetzt einen row-major Kachelplan in normalisierte UVs; die Zuordnung
  entspricht dem 2D-Pfad (`uvMin.y` ist die Oberkante der Quelle).
- ECS: `engine::ShapeRenderer::tilemap(tiles, material)`. Die Albedo-Textur
  kommt aus dem Material (`Material::setAlbedo(const Image&)`), die Ebene selbst
  ist eine Pool-Range und wird ueber Instanzen vervielfaeltigt.
- Inhaltart: `RenderContentKind::Textured` fuer Kachelebenen, gemessen in
  `DrawGroup::kind` und `DrawRangeInfo3d::contentKind`.
- Tests: `[shapes][meshbuilder][tilemap]` (Raster, UVs, entartete Kacheln,
  Beschreibungsgleichheit) und `[engine][rendersystem][tilemap]` (eine Ebene,
  zwei Instanzen, ein Pool-Mesh, eine Draw-Gruppe, 24 Indizes,
  Frame-Layout-Treffer ohne Pool-Aenderung, neue Kachel = ein Append).
- Farb-Raster (`StaticBatch2d::addRaster`) bleiben im 2D-Batch: sie brauchen
  Vertex-Farben, die das 3D-Mesh-Layout nicht hat.

### 2.53 Duenne Linien im 3D-Pfad als echte Linien (T19, T20)

`LineStyle` mit Breite <= 1 erzeugte im 3D-Pfad ein Maschenband minimaler Breite.
Jetzt bleibt eine duenne Linie eine Linienliste und wird mit `GL_LINES` gezeichnet.

- `BuildLineSegmentsMesh(from, to)` und `BuildPolylineSegmentsMesh(points, closed)`:
  ein Vertex pro Punkt, je zwei Indizes pro Segment, entartete Segmente entfallen.
- `BuildShapeMesh3d` waehlt nach Stil: Breite <= 1 -> Linienliste
  (`"line segments"`, `"polyline segments"`, `"spline segments"`), Breite > 1 ->
  Maschenband mit Cap, Join und Strichmuster wie bisher.
- Duennes Strichmuster bleibt eine Linienliste: `BuildDashedSegmentsMesh()`
  zerlegt die Punktkette nach Bogenlaenge in Striche (dieselbe Rechnung wie der
  2D-Tessellator, inklusive Nahtpunkt einer geschlossenen Polylinie) und schreibt
  jeden Strich als Segmentkette.
- `RenderContentKind::Line` traegt die Topologie: `ExtractSystem` setzt sie fuer
  duenne Linien, Polylinien und Splinezuege, `CommandGroup::kind` erbt sie.
- Renderer: `Batch3d::Instance::kind` entscheidet den Draw-Modus. Linien-Instanzen
  sortieren am Ende der Instanzliste, ihre Gruppen bilden den Abschluss der
  Kommandoliste, und `FrameData::lineCommandStart`/`FrameLayout3d::lineCommandStart`
  merken sich die Grenze. Der Bindless-Pfad zeichnet in zwei Aufrufen
  (`GL_TRIANGLES`, dann `GL_LINES`), der klassische Pfad und die Schattenpaelle
  waehlen den Modus pro Gruppe (`DrawModeOf()`).
- Eine Draw-Gruppe endet jetzt auch an der Inhaltart: dasselbe Mesh kann als
  Flaeche und als Linienzug eingereicht werden.
- Tests: `[shapes][meshbuilder][segments]` (Segmentzahlen, entartete Punkte,
  duenne und dicke Beschreibung, Strichmuster offen und geschlossen) und
  `[engine][rendersystem][lines][thin]` (Engine-Gruppen `Line`/`Shape`,
  Linien-Bereiche am Ende der Kommandoliste, gerade Indexzahlen,
  `line segments` mit zwei Vertexen).

### 2.54 MeshFont als Datei-Asset (T02, T36)

Der 3D-Text-Test nutzte bisher die eingebettete Schrift. Jetzt laeuft eine
gebackene Schriftdatei durch denselben persistenten Pfad.

- Test `[drawapi][assets][text3d][file]`: aus der eingebetteten Schrift wird eine
  `.sglfont`-Datei gebacken (`Font3d::saveBinary`), mit `Font3d::FromFile`
  zurueckgeladen und ueber `AssetRegistry` mit stabiler AssetId gefuehrt.
- Die geladene Font verhaelt sich wie jedes andere Asset: ein
  `TextMeshCache3d`-Eintrag, ein Pool-Mesh, danach nur Instanzen;
  Frame-Layout-Treffer ohne Pool-Aenderung.
- Der Draw-Bereich nennt die Inhaltart `Text`, den Draw-Modus `Triangles` und die
  Schattenentscheidung des Materials.
- Die Registry-Diagnose ist Teil des Tests: AssetId gueltig, Name ablesbar,
  `remove` macht die ID ungueltig.

### 2.55 Compaction-Bilanz pro Puffer in Bytes (T34)

Die Compaction-Entscheidung zahlte vorher Vertexe und Indizes als Stuecke:
256 tote Vertexe oder 512 tote Indizes loesten die Verdichtung aus. Ein Vertex
kostet im Pool aber ein Vielfaches eines Index, deshalb war die Indexschwelle
im Verhaeltnis viel zu billig.

- Die Bilanz wird pro Puffer in Bytes bewertet: `deadVertexBytes` gegen
  `liveVertexBytes`, `deadIndexBytes` gegen `liveIndexBytes`. Ein dichter
  Index-Puffer ueberdeckt einen fragmentierten Vertex-Puffer nicht und
  umgekehrt.
- Untergrenze: unter 16 KiB toten Bytes in einem Puffer bleibt der Pool
  unangetastet, auch wenn der Anteil toten Raums hoch ist.
- Verdichtet wird weiterhin gemeinsam: `RebuildPool()` baut beide Puffer in einem
  Schritt kompakt neu und gibt Kapazitaet zurueck.
- Test `[render3d][cache][compaction][balance]`: sieben Churn-Frames mit 200
  toten Vertexen und 570 toten Indizes verdichten nicht (die alte Indexregel
  haette verdichtet); ab 19200 toten Vertex-Bytes entscheidet der Vertex-Puffer
  allein, obwohl der Index-Puffer weit unter seiner Untergrenze bleibt. Der
  Compaction gibt Kapazitaet zurueck (`geometryPoolBytes` sinkt).
- Der bestehende Test `[render3d][cache][compaction]` bleibt unveraendert gruen:
  dieselbe Compaction-Frequenz, dieselbe Kapazitaetsbilanz.

### 2.56 Draw-Modus und Schattenentscheidung in der Diagnose (T31, T19)

Der Draw-Modus war bisher nur implizit ablesbar: `contentKind == Line`
bedeutete `GL_LINES`, war aber nicht selbst gemessen.

- `sgl/Render3d.hpp` fuehrt `RenderDrawMode3d` ein (`Triangles`, `Lines`).
- `DrawRangeInfo3d` traegt zusaetzlich `drawMode` (womit die Gruppe gezeichnet
  wurde) und `castsShadow` (ob die Gruppe in die Schattenpaelle gezeichnet
  wird). Beides kommt direkt aus der Draw-Gruppe des Frames.
- Schattenentscheidung fuer Linien: der Schattenpass ueberspringt Gruppen ohne
  Schatten, und `group.castsShadow` folgt dem Material (`Material::setCastsShadow`).
  Eine duenne Linie schreibt also nur dann Tiefen, wenn ihr Material Schatten
  wirft - die Gestaltungsfrage ist damit auf das Material gelegt.
- Test: `[engine][rendersystem][lines][thin]` prueft zusaetzlich `drawMode`
  (`Lines` fuer duenne Linien, `Triangles` fuer das Maschenband) und
  `castsShadow` (Linienmaterial false, Bandmaterial true).
- Test `[drawapi][assets][text3d][file]` prueft `drawMode == Triangles` und
  `castsShadow` fuer einen statischen 3D-Text ohne Material.

---


Neue Tests:

- `tests/test_input_system.cpp`
  - Rohinput wird in `engine::InputState` übersetzt.
  - `quit` erscheint nur an der Taste-Kante.
  - `InputSystem` schreibt den ECS-Singleton.

- `tests/test_main_window.cpp`
  - `CreateMainWindow()` ist idempotent.
  - `GetMainWindow()` liefert das Hauptfenster.
  - `DestroyMainWindow()` entfernt das globale Handle.

Neue Tests für die Render-/ECS-Architektur:

- `tests/test_asset_registry.cpp`
  - stabile AssetHandles mit Generation
  - typgetrennte Handles
  - wiederverwendete Slots bleiben für alte Handles ungültig

- `tests/test_render_instance.cpp`
  - `InstanceBuffer` sammelt Instanzdaten pro Frame
  - `BuildDrawGroups` gruppiert stabil nach Mesh/Material
  - `RenderSlotAllocator` nutzt Free-List und Slot-Reuse

- `tests/test_extract_system.cpp`
  - statische und dynamische Records
  - Draw-Gruppen für gleiche Mesh/Material-Kombination
  - `RenderDirty` rebuildet nur statische Records
  - Slots werden bei Entity-Zerstoerung freigegeben und wiederverwendet

- `tests/test_render_system_static.cpp`
  - `RenderSystem` trennt statische und dynamische Mesh-Instanzen
  - `RenderDirty` wird nach Extraktion entfernt

- `tests/test_render_cache.cpp`
  - gleiches Mesh wird im zweiten Frame nicht erneut in den Geometrie-Pool
    hochgeladen
  - Transform-Aenderung erhoht nur Instanz-Uploads
  - Material-Aenderung erhoht nur Material-Uploads, nicht den Geometrie-Pool
  - `FormatRender3dStats()` zeigt Diagnosezaehler einschliesslich Pool-Revision

- `tests/test_static_batch2d.cpp`
  - statischer 2D-Batch baut Geometrie nur bei neuen Kommandos neu auf
  - Rechtecke, Kreise, Linien, Polygone und Polylinien werden gesammelt
  - `AppendBatch2d()` haelt vorhandene 2D-Kommandos erhalten

- `tests/test_text_mesh_cache.cpp`
  - `BuildTextMesh`-Ergebnisse werden nach Font/Text/Size/Depth/Quality gecacht
  - `getShared()` liefert denselben `shared_ptr<Mesh>`-Cacheeintrag

- `tests/test_primitive_cache.cpp`
  - prozedurale 3D-Primitive werden pro Schluessel stabil gecacht
  - unterschiedliche Segmentzahlen erzeugen unterschiedliche Meshes

- `tests/test_render_system_text3d.cpp`
  - `Text3d` wird vom `RenderSystem` in den 3D-Batch uebersetzt
  - der Text nutzt den internen `TextMeshCache3d`
  - der Cache bleibt über Frames stabil (`textMeshCacheSize()`)

- `tests/test_render_system_static2d.cpp`
  - `RenderSystem::staticBatch2d()` wird pro Frame einmal eingereicht
  - ohne neue Kommandos bleibt die statische 2D-Geometrie unveraendert

- `tests/test_render_system_static.cpp`
  - `[engine][rendersystem][staticbatch3d]` prueft den persistenten statischen
    3D-Batch und seine Rebuild-Zahl

- `tests/test_render_cache.cpp`
  - `[render3d][cache][staticbatch]` prueft statischen und dynamischen Batch im
    selben Frame gegen denselben Geometrie-Pool
  - `[render3d][cache][batchlayout]` prueft den Batch-Layout-Cache: unveraenderter
    Batch -> Cache-Treffer, neuer Batch -> nur eigenes Layout neu
  - `[render3d][cache][info]` prueft die oeffentliche Mesh-/Material-Cache-Diagnose
  - `[render3d][cache][framelayout]` prueft den Frame-Layout-Cache (Sortierung,
    Gruppen, Kommandos, Instanzmatrizen)
  - `[render3d][cache][poolgrowth]` prueft den inkrementellen Geometrie-Pool
    (Anhaengen statt Komplettaufbau, stabile Mesh-Ranges)
  - `[render3d][cache][assetids]` prueft AssetIds in Mesh- und Material-Cache

- `tests/test_render_cache.cpp`
  - `[engine][rendersystem][drawgroups]` vergleicht `ExtractSystem::groupCount()`
    mit `Render3dStats::batches` und prueft die Mesh-Ranges im Pool
  - `[render3d][cache][assetrebind]` prueft AssetId-Wiedersuchen nach Umzug von
    Mesh und Material

- `tests/test_static_batch2d.cpp`
  - `[render2d][staticbatch][raster]` prueft die Laufzusammenfassung eines
    Farb-Rasters
  - `[render2d][staticbatch][tilemap]` prueft den Kachelplan einer Textur

- `tests/test_render_cache.cpp`
  - `[render3d][cache][instancebuffer]` prueft die persistenten Instanz-SSBOs
  - `[engine][rendersystem][instancecache]` prueft sie ueber den ECS-Pfad

- `tests/test_render_cache.cpp`
  - `[render2d][cache]` prueft die GPU-Geometrie pro 2D-Batch (Upload,
    Cache-Treffer bei unveraendertem Inhalt, Neu-Upload bei Aenderung)
  - `[render3d][cache][eviction]` prueft die Karenzzeit des Geometrie-Pools
    (`meshGraceFrames`) und das nachfolgende Anhaengen bei Rueckkehr

- `tests/test_shape_meshes.cpp`
  - `[shapes][meshbuilder]` prueft Rechteck und Kreis als 3D-Mesh
  - `[shapes][meshbuilder][polygon]` prueft Ellipse und Polygon mit Loch
  - `[shapes][meshbuilder][spline]` prueft Bezier- und Catmull-Rom-Streifen

- `tests/test_shape_renderer.cpp`
  - `[engine][extract][shapes]` uebersetzt `ShapeRenderer` in Instanzrecords und
    prueft den Form-Mesh-Cache
  - `[engine][rendersystem][shapes]` zeichnet Formen ueber den Geometrie-Pool und
    prueft die Slot-Uploads bei Transform-Aenderungen

- `tests/test_render_cache.cpp`
  - `[render3d][cache][slotupload]` prueft die Delta-Uploads auf den persistenten
    Instanz-SSBOs (nur die geaenderte Instanz, keine Geometrie-Uploads)
  - `[render3d][cache][poolcap]` prueft `maxPoolMeshes`: Verdraengung trotz
    Karenzzeit, Frame-Eintraege bleiben, voruebergehende Ueberschreitung
  - `[render3d][cache][poolbytes]` prueft `maxPoolBytes`: begrenztes Wachstum,
    voruebergehende Ueberschreitung, Compaction des toten Raums

- `tests/test_render_cache.cpp`
  - `[render3d][cache][drawranges]` bildet Engine-Draw-Gruppen auf die
    GPU-Bereiche ab (Mesh-Ranges, lueckenlose Instanzbereiche, AssetIds)
  - `[render3d][cache][drawranges][hit]` prueft die Bereiche bei einem
    Frame-Layout-Treffer

- `tests/test_primitive_renderer.cpp`
  - oeffentliche Primitive-Meshes sind pro Typ/Segmentzahl stabil
  - `PrimitiveRenderer` laeuft durch ExtractSystem und RenderSystem
  - statische Revision bleibt ohne Aenderung konstant

- `tests/test_extract_system.cpp`
  - `[engine][extract][assetids]` prueft stabile AssetIds in Records und
    Draw-Gruppen

- `tests/test_render_cache.cpp`
  - `[render3d][cache][grouphint]` prueft, dass die Gruppen-Hinweise die
    Draw-Reihenfolge bestimmen (auch gegen die Objektadresse), dass gleiches Mesh
    mit zwei Hinweisen zwei Draw-Calls auf dieselbe Pool-Range sind und dass
    Instanzen ohne Hinweis danach folgen
  - `[engine][rendersystem][grouphint]` bildet jede Engine-Draw-Gruppe auf genau
    einen Draw-Bereich mit demselben Hinweis ab und prueft, dass eine neue
    dynamische Gruppe bestehende Hinweise und den persistenten Batch nicht
    verschiebt
  - `[render3d][cache][instancebytes]` prueft `maxInstanceBytes` der persistenten
    Instanzpuffer (voruebergehende Ueberschreitung, Rueckgabe ueberschuessiger
    Kapazitaet, `instBytes=`)

- `tests/test_draw_api.cpp`
  - `[drawapi][2d]` zeichnet entartete 2D-Formen, Linien, Splines, leeren Text und
    ungueltige Texturquellen
  - `[drawapi][3d]` zeichnet Meshes ohne Geometrie, leeren Text, Primitive mit
    Segmentzahl 1 und Null-Skalierung
  - `[drawapi][empty]` prueft leere Frames und Batches nach `clear()`

- `tests/test_line_style.cpp`
  - `[lines][style]` prueft duenne Linien als `GL_LINES`, dicke Linien als Masche,
    Miter/Bevel/Round an Ecken, Square-Cap, `miterLimit`-Uebergang zum Bevel und
    Strichmuster
  - `[lines][style][staticbatch]` prueft dieselben Stile uiber
    `StaticBatch2d::addLine`, `addPolyline` und `addPolygonOutline`

- `tests/test_shape_meshes.cpp`
  - `[shapes][meshbuilder][lines]` prueft `BuildLineMesh` mit Butt-, Square- und
    Round-Cap nach Eckpunktzahl und Flaeche
  - `[shapes][meshbuilder][lines][polygon]` prueft geschlossene und offene
    Polylinien, Bevel-Join und Strichmuster
  - `[shapes][meshbuilder][lines][spline]` vergleicht Spline-Band und Spline-Linienzug
  - `[shapes][meshbuilder][lines]` prueft `BuildShapeMesh3d` fuer `Line`,
    `Polyline` und `Spline` mit `stroked`

- `tests/test_shape_renderer.cpp`
  - `[engine][extract][lines]` uebersetzt `ShapeRenderer::line`, `polyline` und
    `splineStroke` in Records und prueft den Form-Mesh-Cache bei Stil-Aenderung
  - `[engine][rendersystem][lines]` zeichnet statische Linien ueber den
    Geometrie-Pool: zwei Linieninstanzen in einer Draw-Gruppe, neue Pool-Range bei
    Stil-Aenderung ohne Pool-Neuaufbau
  - `[engine][rendersystem][material]` laedt bei Material-Aenderung nur
    Materialdaten: Pool-Meshes, Appends und Updates bleiben gleich
  - `[engine][rendersystem][groups]` haelt die Gruppennummern bestehender
    Mesh/Material-Paare ueber Szenenwechsel stabil und vergibt fuer ein neues Paar
    eine neue Nummer

- `tests/test_render_cache.cpp`
  - `[render3d][cache][churn]` laesst 60 Frames lang Meshes kommen und gehen:
    Pool bleibt bei `maxPoolMeshes`, Kapazitaet bleibt nahe `maxPoolBytes`,
    hoechstens ein Neuaufbau pro Frame, nach der Karenzzeit nur noch ein Eintrag

- `tests/test_shape_renderer.cpp`
  - `[engine][rendersystem][batchsplit]` trennt Primitive, Formen und eigenes
    Mesh in eigene Draw-Bereiche: sechs Instanzen, funf Bereiche, funf
    Pool-Meshes, `groupCount()` gleich der Anzahl der Bereiche, beide Wuerfel
    teilen das Primitive-Cache-Mesh

Test-Infrastruktur:

- `tests/CMakeLists.txt` enthält:
  - `test_input_system.cpp`
  - `test_main_window.cpp`
  - `test_asset_registry.cpp`
  - `test_render_instance.cpp`
  - `test_extract_system.cpp`
  - `test_static_batch2d.cpp`
  - `test_text_mesh_cache.cpp`
  - `test_primitive_cache.cpp`
  - `test_primitive_renderer.cpp`
  - `test_render_system_text3d.cpp`
  - `test_render_system_static2d.cpp`
  - `test_render_system_static.cpp`
  - `test_render_cache.cpp`
  - `test_shape_meshes.cpp`
  - `test_shape_renderer.cpp`
  - `test_draw_api.cpp`
  - `test_line_style.cpp`

Zusätzliche Teststabilisierung:

- `tests/test_meshfont.cpp`
  - Der `ifstream` wird vor `std::filesystem::remove_all()` geschlossen.
  - Damit schlägt der Windows-Test nicht mehr wegen gesperrter Datei fehl.

- `README.md`
  - Neuer Abschnitt "Single-Window- und ECS-Renderarchitektur".
  - Verweist auf `2d_ecs` und `3d_ecs` sowie auf diese Notizdatei.

---

## 4. Verifikation

Ausgeführt:

```powershell
cmake --build cmake-build-debug
ctest --test-dir cmake-build-debug --output-on-failure
```

Ergebnis:

- Vollständiger Build erfolgreich.
- Vollständiger CTest-Lauf erfolgreich.

Gezielte Tests:

```powershell
cmake-build-debug\tests\sgl_tests.exe "[engine][inputsystem]"
cmake-build-debug\tests\sgl_tests.exe "[window][mainwindow]"
cmake-build-debug\tests\sgl_tests.exe "[meshfont][binary]"
cmake-build-debug\tests\sgl_tests.exe "[engine][rendersystem]"
cmake-build-debug\tests\sgl_tests.exe "[engine][extract]"
cmake-build-debug\tests\sgl_tests.exe "[render2d][staticbatch]"
cmake-build-debug\tests\sgl_tests.exe "[render2d][appendbatch]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][textmesh][cache]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][primitivecache]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][material]"
cmake-build-debug\tests\sgl_tests.exe "[engine][rendersystem][text3d]"
cmake-build-debug\tests\sgl_tests.exe "[engine][rendersystem][static2d]"
cmake-build-debug\tests\sgl_tests.exe "[engine][rendersystem][staticbatch3d]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][batchlayout]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][info]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][primitive],[engine][extract][primitive],[engine][rendersystem][primitive]"
cmake-build-debug\tests\sgl_tests.exe "[engine][extract][assetids]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][framelayout]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][poolgrowth]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][assetids]"
cmake-build-debug\tests\sgl_tests.exe "[engine][rendersystem][drawgroups]"
cmake-build-debug\tests\sgl_tests.exe "[engine][instancebuffer],[engine][drawgroups],[engine][slots],[assets][registry],[render3d][cache][persistent]"
cmake-build-debug\tests\sgl_tests.exe "[render2d][cache]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][eviction]"
cmake-build-debug\tests\sgl_tests.exe "[shapes][meshbuilder]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][slotupload]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][poolcap]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][poolbytes]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][drawranges]"
cmake-build-debug\tests\sgl_tests.exe "[engine][extract][shapes],[engine][rendersystem][shapes]"
cmake-build-debug\tests\sgl_tests.exe "[grouphint]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][instancebytes]"
cmake-build-debug\tests\sgl_tests.exe "[drawapi]"
cmake-build-debug\tests\sgl_tests.exe "[lines]"
cmake-build-debug\tests\sgl_tests.exe "[shapes][meshbuilder]"
cmake-build-debug\tests\sgl_tests.exe "[engine][extract][lines],[engine][rendersystem][lines]"
cmake-build-debug\tests\sgl_tests.exe "[engine][rendersystem][material],[engine][rendersystem][groups]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][churn]"
cmake-build-debug\tests\sgl_tests.exe "[engine][rendersystem][batchsplit]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][compaction]"
cmake-build-debug\tests\sgl_tests.exe "[drawapi][assets]"
cmake-build-debug\tests\sgl_tests.exe "[engine][rendersystem][text3d]"
cmake-build-debug\tests\sgl_tests.exe "[engine][rendersystem][contentkind]"
cmake-build-debug\tests\sgl_tests.exe "[drawapi][kind]"
cmake-build-debug\tests\sgl_tests.exe "[engine][rendersystem][tilemap]"
cmake-build-debug\tests\sgl_tests.exe "[shapes][meshbuilder][tilemap]"
cmake-build-debug\tests\sgl_tests.exe "[shapes][meshbuilder][segments]"
cmake-build-debug\tests\sgl_tests.exe "[engine][rendersystem][lines][thin]"
cmake-build-debug\tests\sgl_tests.exe "[render3d][cache][compaction][balance]"
cmake-build-debug\tests\sgl_tests.exe "[drawapi][assets][text3d][file]"
```

Ergebnis:

- InputSystem-Tests bestanden.
- Main-Window-Test bestanden.
- Meshfont-Binary-Test bestanden.
- RenderSystem-Tests bestanden.
- ExtractSystem-Tests bestanden.
- StaticBatch2d-Tests bestanden.
- AppendBatch2d-Test bestanden.
- TextMeshCache3d-Tests bestanden.
- PrimitiveCache3d-Test bestanden.
- Material-Cache-Test bestanden.
- Text3d-RenderSystem-Test bestanden.
- StaticBatch2d-RenderSystem-Test bestanden.
- Persistenter-statischer-3D-Batch-Test bestanden.
- Statischer- und dynamischer-Batch-RenderCache-Test bestanden.
- Batch-Layout-Cache-Test bestanden.
- GPU-Cache-Diagnose-Test bestanden.
- PrimitiveRenderer-Tests (Primitive-Meshes, ExtractSystem, RenderSystem)
  bestanden.
- AssetId-Extraktions-Test bestanden.
- Frame-Layout-Cache-Test bestanden.
- Inkrementeller-Geometrie-Pool-Test bestanden.
- AssetId-GPU-Cache-Test bestanden.
- DrawGroup-/Renderer-Gruppen-Vergleich bestanden.
- AssetId-Rebind-Test (Mesh/Material umgezogen) bestanden.
- StaticBatch2d-Kachelplan- und Raster-Tests bestanden.
- Persistente-Instanzdaten-Tests (direkt und ueber `RenderSystem`) bestanden.
- 2D-Geometrie-Cache-Test (Upload, Treffer, Neu-Upload) bestanden.
- Karenzzeit-/Eviction-Test des Geometrie-Pools bestanden.
- ShapeMeshes-Tests (Rechteck, Kreis, Ellipse, Polygon mit Loch, Spline)
  bestanden.
- Slot-Upload-Test: eine Transform-Aenderung laedt genau eine Instanzmatrix nach,
  ohne Geometrie- und ohne Kommando-Upload bestanden.
- Pool-Obergrenze: Verdraengung trotz Karenzzeit, Frame-Eintraege bleiben
  erhalten bestanden.
- Pool-Bytegrenze: begrenztes Wachstum, voruebergehende Ueberschreitung,
  Compaction des toten Raums bestanden.
- Draw-Bereich-Tests: Engine-Gruppen treffen die GPU-Ranges, Instanzbereiche sind
  lueckenlos, Bereiche bleiben bei Frame-Layout-Treffern gleich bestanden.
- `ShapeRenderer`-Tests (ExtractSystem-Records, Form-Mesh-Cache, RenderSystem
  ueber den Geometrie-Pool, Slot-Upload nach Transform-Aenderung) bestanden.
- Gruppen-Hinweis-Tests: Hinweise bestimmen die Draw-Reihenfolge, jede
  Engine-Gruppe trifft genau einen Draw-Bereich, neue dynamische Gruppen
  verschieben keine bestehende Gruppe und rebuilden den persistenten Batch nicht
  bestanden.
- Instanz-Bytegrenze: 300 Instanzen ueberschreiten 4096 Bytes, ein kleiner Frame
  gibt die Kapazitaet zurueck, `instBytes=` erscheint in der Statistik bestanden.
- Zeichen-API: entartete und leere Eingaben in 2D und 3D brechen nicht, leere
  Frames melden null bestanden.
- Linienstil: duenne Linien bleiben `GL_LINES`, dicke werden als Masche
  expandiert; Miter, Bevel und Round unterscheiden sich nach Eckpunktzahl,
  Square-Cap verlaengert um die halbe Breite, `miterLimit` macht aus dem
  Spitzwinkel einen Bevel, Strichmuster verkleinern die Flaeche bestanden.
- Statische Linien-Meshes: Cap- und Join-Flaechen stimmen mit der dynamischen
  2D-Tessellation ueberein, Band und Linienzug unterscheiden sich bei derselben
  Kurve bestanden.
- Linien im ECS-Pfad: zwei gleiche Linienbeschreibungen teilen Mesh, Pool-Range
  und Draw-Gruppe; eine Stil-Aenderung erzeugt genau eine neue Pool-Range ohne
  Pool-Neuaufbau bestanden.
- Material-Aenderung im ECS-Pfad: nur Material-Uploads, keine Geometrie-Appends
  und keine Updates bestanden.
- Draw-Gruppen-Stabilitaet: Gruppennummern bestehender Paare bleiben nach
  Entity-Wechsel gleich, ein neues Paar bekommt eine neue Nummer, ohne Aenderung
  wachsen weder Gruppen noch Pool-Meshes bestanden.
- Szenenwechsel-Dauerlauf: 60 Frames mit 48 verschiedenen Meshes halten den Pool
  bei `maxPoolMeshes`, die Kapazitaet bleibt nahe `maxPoolBytes`, pro Frame
  hoechstens ein Neuaufbau, nach der Karenzzeit bleibt ein Eintrag bestanden.
- Batch-Trennung: Primitive, Formen und eigenes Mesh werden zu funf
  Draw-Bereichen mit funf Pool-Meshes, gleiche Primitivart und gleiche
  Formbeschreibung verschmelzen, `groupCount()` entspricht der Anzahl der
  Bereiche bestanden.
- Compaction-Zeitpunkt: ohne Intervall waechst der Pool ueber 32 Frames nur durch
  Anhaengen, mit Intervall 8 wird regelmaessig verdichtet, jeder Neuaufbau ist ein
  Intervall-Compaction, und die Kapazitaet sinkt unter den Stand ohne Intervall
  bestanden.
- Model-Asset direkt: `character.glb` in einem persistenten Batch wird einmal
  hochgeladen, danach keine Rebuilds, keine Appends, keine Updates, dafuer
  Frame-Layout-Treffer; jeder Draw-Bereich liegt auf genau einem Modell-Mesh
  bestanden.
- Model-Asset im ECS-Pfad: `zombie.fbx` mit acht statischen Instanzen fuellt den
  Pool pro Modell-Mesh, nicht pro Instanz, der dynamische Batch bleibt leer
  bestanden.
- 3D-Text der eingebetteten Schrift: ein Cache-Mesh fuer zwei gleiche Texte, ein
  Pool-Mesh, ein zusaetzlicher Append nach Textwechsel, Eviction nach Karenzzeit
  bestanden.
- Statischer Text3d im persistenten Batch: statischer und dynamischer Text
  trennen sich, drei unveraenderte Frames ohne Batch-Rebuild, ein Textwechsel mit
  genau einem Rebuild bestanden.
- Inhaltart pro Gruppe: Engine-Gruppen mit Primitive/Form/MeshAsset, GPU-Bereiche
  zusätzlich mit Text; direkte Instanzen ohne Hinweis bleiben `Unknown` bestanden.
- Kachelebene: Raster, normalisierte UVs, entartete Kacheln und
  Beschreibungsgleichheit bestanden; im ECS-Pfad eine Ebene mit zwei Instanzen,
  ein Pool-Mesh, eine Draw-Gruppe mit `Textured`, 24 Indizes, unveraenderte Frames
  ohne Pool-Aenderung und mit Frame-Layout-Treffer, eine neue Kachel mit genau
  einem Append bestanden.
- Linienlisten: Segmentzahlen, entartete Punkte, duenne und dicke Beschreibung,
  offenes und geschlossenes Strichmuster bestanden; im ECS-Pfad trennen sich
  `Line` und `Shape`, die Linien-Bereiche stehen am Ende der Kommandoliste, ihre
  Indexzahlen sind gerade, und `line segments` traegt zwei Vertexe bestanden.
- MeshFont-Datei-Asset: Backen, Zurueckladen, Registry-AssetId und persistenten
  Textpfad (ein Pool-Mesh, Frame-Layout-Treffer ohne Pool-Aenderung, Inhaltart
  `Text`, Draw-Modus `Triangles`) bestanden.
- Compaction-Bilanz: toter Raum unter der Byte-Untergrenze verdichtet nicht,
  toter Vertex-Raum ab 16 KiB entscheidet allein, Kapazitaet wird zurueckgegeben;
  der bestehende Compaction-Test bleibt mit gleicher Frequenz bestanden.
- Draw-Modus-Diagnose: `drawMode` und `castsShadow` in den Draw-Bereichen sind
  fuer Linien (`Lines`, Materialentscheidung) und Flaechen (`Triangles`) gemessen.
- Win32-Fensterklasse haelt mehreren Fenster-Lebenszyklen stand; alle
  OpenGL-Tests im selben Lauf laufen jetzt ohne Ueberspringen.
- AssetRegistry-, InstanceBuffer-, DrawGroup-, Slot-, RenderCache- und
  Stats-Tests bestanden.

Zaehlen des letzten vollen Laufs:

```text
test cases:  357 |  314 passed | 43 skipped
assertions: 9762 | 9762 passed |  0 skipped
```

43 Ueberspringungen sind ausschliesslich X11-/DISPLAY-abhaengige Tests. Der volle
Lauf meldet keine OpenGL-Fehler mehr; insbesondere sind die Query-Fehler des
2D-Timers verschwunden (2.40).

---

## 5. Wichtige Designentscheidungen

### Fenster-Handle

Das Fenster ist global erreichbar, aber nicht als ECS-Komponente gespeichert.

Begründung:

- flecs verschiebt Komponenten zwischen Archetypen.
- Rohe Fenster-/GL-Handles in Komponenten sind fehleranfällig.
- Systeme dürfen auf das globale Handle zugreifen; Komponenten nicht.

### Input

Input wird zentral im `InputSystem` gelesen.

Begründung:

- Gameplay soll unabhängig von Fenstertyp und Roh-Tastaturarrays sein.
- Rebinding bleibt zentral möglich.
- Tests können `sgl::InputState` direkt setzen.

### Kompatibilität

`CreateWindow()`/`InitWindow()` bleiben erhalten.

Begründung:

- Ältere Beispiele und Tests sollen nicht sofort brechen.
- `GetMainWindow()` kann auf das aktuelle Fenster zurückfallen.

---

## 6. Status und umgesetzte Aufgaben

### Erledigt in dieser Runde

- Mesh-/Geometrie-Upload-Zaehler im Renderer.
- Test: gleiches Mesh in zwei Frames wird nicht erneut in den Geometrie-Pool
  hochgeladen.
- Test: Transform-Aenderung erhoht nur Instanz-Uploads.
- `RenderDirty`-Observer fuer `Transform`/`MeshRenderer`.
- ExtractSystem fuer statische und dynamische Instanzen.
- Slot-Allokation und Free-List mit OnAdd/OnRemove-Observern.
- Instanzdaten kompakt nach Mesh/Material gruppieren.
- RenderSystem nutzt ExtractSystem und zaehlt statische/dynamische Instanzen.
- Debug-/Stats-Funktion `FormatRender3dStats()` und HUD-Zeile in ECS-Beispielen.
- `StaticBatch2d` fuer statische 2D-Formen und `2d_ecs`-Hintergrund.
- `TextMeshCache3d` fuer gecachte `BuildTextMesh`-Meshes und `3d_ecs`-Stattext.
- Interne `GpuMesh3d`-Struktur und `GeometryPool3d::revision` fuer
  Cache-Invalidierung.
- `Render3dStats` zeigt Pool-Meshanzahl, Revision und Material-Cache-Groesse.
- Batch-Layout-Cache (`Batch3d::getId()`/`getRevision()` + `BatchLayout3d`).
- Oeffentliche GPU-Cache-Diagnose `GetRender3dMeshCacheInfo()` und
  `GetRender3dMaterialCacheInfo()`.
- `PrimitiveKind3d`/`GetPrimitiveMesh3d()` und die ECS-Komponente
  `PrimitiveRenderer`.
- AssetIds in `RenderInstanceRecord`, `DrawGroup` und `ExtractSystem`.
- Frame-Layout-Cache: Sortierung, Gruppen, Kommandos und Instanzmatrizen werden
  nur bei Aenderung neu gebaut (`frameLayoutRebuilds`/`frameLayoutCacheHits`).
- Inkrementeller Geometrie-Pool: Anhaengen statt Komplettaufbau, gezielte
  Range-Updates, Stabilitaet von `baseVertex`/`firstIndex`
  (`geometryPoolAppends`/`geometryPoolUpdates`).
- AssetIds reichen bis in den GPU-Cache (`GpuMesh3d::assetId`,
  `GpuMaterial3d::assetId`, Diagnosefelder `assetId`).
- AssetId-Index im Geometrie-Pool und im Material-Cache: Eintraege bleiben
  erhalten, wenn Mesh oder Material umziehen (`rebinds`, `materialRebinds`).
- GPU-Materialien auf dem Heap (`unique_ptr<GpuMaterial3d>`), damit ihre Adresse
  bei einem Rebind stabil bleibt.
- `StaticBatch2d` baut Kachelplaene (`addTile`, `addTilemap`) und Farb-Raster
  (`addRaster`) mit Laufzusammenfassung.
- Persistente Instanz-SSBOs: unveraenderte Frames laden Matrizen und Kommandos
  nicht neu (`instanceUploadSkips`, `uploadSkip=`), auch ueber den ECS-Pfad.
- Delta-Uploads auf diesen SSBOs: eine geaenderte Instanz laedt nur ihre Matrix
  nach (`instanceSlotUploads`, `slotUpload=`, 2.34).
- Geometrie-Pool mit Karenzzeit und harte Obergrenze (`meshGraceFrames`,
  `maxPoolMeshes`, 2.32 und 2.35).
- Statische 2D-Formen als 3D-Meshes (`sgl/ShapeMeshes.hpp`) und als ECS-Komponente
  `engine::ShapeRenderer` mit `ShapeMeshCache3d` (2.33 und 2.36).
- Gruppen-Hinweise bis in den Renderer: `ExtractSystem` vergibt stabile
  Gruppennummern pro Mesh/Material, `Batch3d` nimmt sie an, `BuildFrameData()`
  folgt ihnen statt nach Objektadresse zu sortieren, und `DrawRangeInfo3d::group`
  ordnet jede Engine-Gruppe ihrem GPU-Bereich zu (2.38).
- Bytegrenze der persistenten Instanzpuffer (`maxInstanceBytes`,
  `ClampInstanceCapacity()`, `instanceBytes`/`instBytes=`, 2.39).
- Regressionstests der Zeichen-API mit entarteten und leeren Eingaben (T36, 2.40).
- Leere 3D-Frames setzen Statistik und Draw-Bereiche zurueck statt die des
  vorherigen Frames zu melden (2.40).
- 2D-GPU-Timer pro Kontext im `Render2dDevice` statt `thread_local`; damit keine
  Query-Fehler mehr nach Fensterneuanlagen (2.40).
- Oeffentlicher Linienstil `LineStyle` mit Cap, Join, `miterLimit` und
  Strichmuster, als Ueberladung neben allen `f32 thickness`-Varianten (T19, T20,
  2.41).
- Gemeinsame Strich-Tessellation in `src/gl/StrokeTessellate.hpp/.cpp`, benutzt
  vom dynamischen 2D-Pfad und den statischen Form-Meshes (2.42).
- Statische Linien als 3D-Meshes: `BuildLineMesh`, `BuildPolylineMesh`,
  `BuildSplineStrokeMesh`, `ShapeKind3d::Line`/`Polyline`, `LineStyle` in
  `ShapeDescription`, ECS-Fabriken `line`, `polyline`, `splineStroke` (2.43).
- `StaticBatch2d` speichert den Linienstil pro Kommando und kennt
  `addPolygonOutline` (2.44).
- Test fuer lange Szenenwechsel: 60 Frames, 48 Meshes, Pool bleibt bei
  `maxPoolMeshes`, Kapazitaet nahe `maxPoolBytes`, hoechstens ein Neuaufbau pro
  Frame.
- Tests fuer Material-Aenderung ohne Geometrie-Uploads und fuer Form-Aenderung
  mit genau einer neuen Pool-Range.
- Test fuer stabile Gruppennummern ueber Szenenwechsel.
- Test fuer die Trennung von Primitive-, Form- und Mesh-Instanzen in eigene
  Draw-Bereiche (`[engine][rendersystem][batchsplit]`, 2.45).
- `examples/2d/2d_ecs.cpp` zeichnet Gratlinie mit Round-Join, gestrichelte
  Weglinie und Polygon-Umriss im statischen 2D-Batch;
  `examples/3d/3d_ecs.cpp` zeichnet Levelrand, Leitlinien mit Strichmuster und
  eine Kurve als statische Linien-Meshes (2.46).
- Geplanter Compaction-Zeitpunkt des Pools: `poolCompactionFrames`,
  `geometryPoolCompactions`/`compact=`, Kapazitaetsrueckgabe in `RebuildPool()`
  (2.47).
- Tests mit geladenen Assets: Modell-Meshes persistent im Pool, statische
  ECS-Instanzen eines Modells, 3D-Text der eingebetteten Schrift
  (`tests/test_draw_assets.cpp`, 2.48).
- Statischer 3D-Text laeuft ueber den persistenten Batch
  (`collectStaticText3d()`, Text-Signatur, `m_staticTextMeshes`) (2.49).
- `RenderSystem::onRender()` uebernimmt die Frame-Einstellungen des
  `FrameGraph` als Basis (2.50).
- Inhaltart pro Draw-Gruppe: `sgl/RenderContent.hpp` (`RenderContentKind`),
  `Batch3d::Instance::kind`, `CommandGroup::kind`,
  `DrawRangeInfo3d::contentKind`, `RenderInstanceRecord::kind`,
  `DrawGroup::kind` (2.51).
- Kachelebene als ein persistentes Mesh: `ShapeKind3d::Tilemap`, `ShapeTile`,
  `BuildTilemapMesh()`, `MakeShapeTiles()`, `engine::ShapeRenderer::tilemap()`
  und `RenderContentKind::Textured` (2.52).
- Duenne Linien im 3D-Pfad als Linienlisten: `BuildLineSegmentsMesh()`,
  `BuildPolylineSegmentsMesh()`, `BuildDashedSegmentsMesh()`,
  `RenderContentKind::Line`, `lineCommandStart` und der Zwei-Aufruf-Pfad
  (`GL_TRIANGLES`, dann `GL_LINES`) (2.53).
- MeshFont als Datei-Asset im Test: `.sglfont` backen, `Font3d::FromFile`,
  `AssetRegistry`-AssetId und persistenten Textpfad (2.54).
- Compaction-Bilanz pro Puffer in Bytes mit 16-KiB-Untergrenze (2.55).
- Draw-Modus und Schattenentscheidung in der Diagnose: `RenderDrawMode3d`,
  `DrawRangeInfo3d::drawMode` und `DrawRangeInfo3d::castsShadow` (2.56).
- MSAA-unabhaengiges Linien-AA im 2D-Renderer: `LineStyle::antialias`,
  `StrokeGeometry::local` und der Fragment-Shader-Modus 5
  (`[lines][style][aa]`).
- Farb-Raster als persistentes Mesh mit Vertex-Farben: `ShapeKind3d::Raster`,
  `BuildRasterMesh`, `ShapeRenderer::raster` (`[shapes][meshbuilder][raster]`,
  `[engine][rendersystem][raster]`).
- 2D-Batches teilen die Mesh-Builder des 3D-Pfads: `DrawMesh2d`,
  `StaticBatch2d::addMesh`, `addTilemap`/`addRaster` ueber
  `BuildTilemapMesh`/`BuildRasterMesh` (`[render2d][staticbatch][mesh]`).
- 2D-Kommandos sind nach Zeichenpfad klassifiziert und werden entsprechend
  gruppiert/gezaehlt (`Render2dCommandKind`, `Batch2d::getCommandKind()`,
  `[render2d][batches]`).
- Single-Window-Smoke-Test: InputState -> Gameplay -> 2D/3D -> HUD
  (`[window][smoke]`).

### Prioritaet 1: GPU-Cache expliziter machen

- Interne `GpuMesh3d`-Struktur, Pool-Revision, CPU-Spiegel und Kapazitaeten sind
  vorhanden; der Pool waechst inkrementell statt pro Frame neu aufgebaut zu werden.
- Material-Uploads werden ueber `Material::getId()` bei Setter-Aenderungen
  invalidiert.
- AssetIds sind in den Cache-Eintraegen gespeichert, in der Diagnose sichtbar und
  werden als zweiter Index benutzt: `GeometryPool3d::byAsset` und
  `Render3dDevice::materialAssets` finden Eintraege wieder, wenn das CPU-Objekt
  umgezogen ist.
- Umgesetzt: Karenzzeit (`meshGraceFrames`, 2.32), Obergrenze der Anzahl
  (`maxPoolMeshes`) und der GPU-Bytes (`maxPoolBytes`), Compaction bei totem Raum
  und `UnregisterPoolAsset()`, das den AssetId-Index bei jeder Entfernung mit
  aufraeumt.
- Umgesetzt: die Grenze fuer die Instanzpuffer analog zu `maxPoolBytes`
  (`maxInstanceBytes`, `ClampInstanceCapacity()`, `instBytes=`, 2.39).
- Umgesetzt: langer Szenenwechsel getestet (60 Frames, 48 verschiedene Meshes,
  sliding window von 8 Instanzen): Pool bleibt bei `maxPoolMeshes`, die
  Kapazitaet bleibt nahe `maxPoolBytes`, pro Frame hoechstens ein Neuaufbau, nach
  der Karenzzeit bleibt ein Eintrag (`[render3d][cache][churn]`).
- Umgesetzt: der Compaction-Zeitpunkt jenseits der Fragmentierungsregel
  (`poolCompactionFrames`, `compact=`, 2.47). Der Churn-Test laeuft weiterhin ohne
  Compaction (der Pool bleibt klein genug); der Compaction-Test deckt den
  Intervallfall und die Kapazitaetsrueckgabe ab.
- Umgesetzt: die Compaction-Bilanz ist pro Puffer in Bytes gewichtet, mit
  16-KiB-Untergrenze pro Puffer; ein dichter Index-Puffer ueberdeckt einen
  fragmentierten Vertex-Puffer nicht und umgekehrt (2.55,
  `[render3d][cache][compaction][balance]`).

### Prioritaet 2: Instanz-Upload direkt aus ECS-Records

- Instanzmatrizen und Instanz-Kommandos liegen zusaetzlich zu den Ring-Slots in
  persistenten SSBOs. Bleibt das Frame-Layout gleich, werden sie gar nicht erst
  neu hochgeladen (`instanceUploadSkips`).
- `ExtractSystem`-Records laufen weiterhin ueber `Batch3d`; eine direkte GPU-
  Instanzabgabe der Records ist damit nicht mehr noetig, solange ganze Frames
  unveraendert bleiben.
- Umgesetzt: feingranulare Instanz-Uploads als Delta auf den persistenten
  Instanz-SSBOs (2.34). `Batch3d::setInstanceTransform()` aendert eine Instanz,
  `UploadInstanceDelta()` laedt nur die geaenderten Matrizen in zusammenhaengenden
  Laeufen nach. Dafuer war kein zweiter Instanz-Buffer und kein Hinweis im
  Kommando noetig: die Shader lesen weiterhin SSBO 1.
- Umgesetzt: die Draw-Gruppen der Engine sind gegen die GPU-Bereiche getestet.
  `GetRender3dDrawRanges()` liefert pro Gruppe Index-Range, Vertex-Range und
  Instanzbereich des Frames (`RecordDrawRanges()`, 2.37).
- Umgesetzt: die Gruppenreihenfolge der Engine erreicht den Renderer als Hinweis
  pro Instanz (`ExtractSystem::groupIndexFor()`,
  `Batch3d::addInstance(..., group)`, `kNoDrawGroup3d`, 2.38). `BuildFrameData()`
  sortiert hint-belegte Instanzen nach Hinweis statt nach Objektadresse, und
  `DrawRangeInfo3d::group` ordnet jede Engine-Gruppe genau einem GPU-Bereich zu.
- Umgesetzt: stabile Gruppennummern sind getestet. Bestehende Mesh/Material-Paare
  behalten ihre Nummer, wenn Entities verschwinden und neue dazukommen; ein neues
  Paar bekommt eine neue Nummer (`[engine][rendersystem][groups]`).
- Erkenntnis: die Hinweise senken die Batch-Layout-Rebuilds nicht. Der
  Layout-Schluessel besteht aus Batch-Id, Revision und Instanzanzahl, nicht aus
  Gruppennummern. Was die Hinweise stabil halten, ist die Draw-Reihenfolge: die
  Bereiche in `GetRender3dDrawRanges()` bleiben denselben Gruppen zugeordnet, auch
  wenn die Szene wechselt.
- Die direkte Kommandouebernahme der Engine in den Frame ist bewusst nicht
  umgesetzt: die Hinweise sind deckungsgleich mit den Renderer-Gruppen, ein
  zweiter Kommandopfad braechte keinen Mehrwert.

### Prioritaet 3: 2D-/Primitive-Batch-Ausbau

- Shape-/Line-/Textured-/Text-Batches sind im Renderer explizit getrennt:
  `Render2dCommandKind`, `Batch2d::getCommandKind()`, Gruppierung nach Art und
  per-Kind-Zaehler in `Render2dStats`.
- Statische 2D-Builder sind mit `StaticBatch2d` begonnen (`addTile`, `addTilemap`,
  `addRaster`).
- Statische Formen sind zusaetzlich als 3D-Meshes verfuegbar (`ShapeMeshes`,
  `ShapeDescription`, `ShapeMeshCache3d`, ECS `ShapeRenderer`).
- Umgesetzt: Linien laufen auf beiden Pfaden durch dieselbe Tessellation
  (`sgl::detail::TessellateStroke`). Als statische Formen sind sie jetzt
  persistente 3D-Meshes im Geometrie-Pool (`BuildLineMesh`, `BuildPolylineMesh`,
  `BuildSplineStrokeMesh`, ECS `ShapeRenderer::line`/`polyline`/`splineStroke`).
- Umgesetzt: duenne Linien sind echte Linienlisten (`GL_LINES`) statt schmaler
  Maschenbaender, duennes Strichmuster bleibt eine Segmentkette (2.53).
- Umgesetzt: ein Kachelplan ist ein persistentes Mesh pro Ebene
  (`ShapeKind3d::Tilemap`, `BuildTilemapMesh`, `MakeShapeTiles`,
  `engine::ShapeRenderer::tilemap`) mit `RenderContentKind::Textured` (2.52).
- Umgesetzt: Farb-Raster sind ein persistentes Mesh mit Vertex-Farben
  (`ShapeKind3d::Raster`, `BuildRasterMesh`, `ShapeRenderer::raster`). Der
  2D-Batch nutzt denselben Builder (`StaticBatch2d::addRaster`).
- Umgesetzt: gebackene Meshes koennen direkt in einen 2D-Batch
  (`DrawMesh2d`, `StaticBatch2d::addMesh`) und `addTilemap`/`addRaster` bauen
  ueber `BuildTilemapMesh`/`BuildRasterMesh`. Damit teilen 2D- und 3D-Pfad
  dieselbe Mesh-Beschreibung.
- PrimitiveCache3d ist getestet; die Batch-Trennung von Primitiven, Formen und
  Meshes laeuft ueber die Draw-Gruppen und ist getestet (2.45). Eine eigene
  `PrimitiveBatch3d`-Klasse ist nicht noetig.
- Umgesetzt: Inhaltart pro Draw-Gruppe ist sichtbar (`RenderContentKind`:
  `Primitive`, `Shape`, `MeshAsset`, `Text`, `Textured`, `Line`) und entscheidet
  im Renderer ueber den Draw-Modus (2.51, 2.52, 2.53).
- Font3d-Text-Mesh-Cache ist mit `TextMeshCache3d` umgesetzt.

### Prioritaet 4: Dokumentation

- README-Abschnitt:
  - Single Window
  - InputSystem
  - statische/dynamische Renderpfade
  - ECS-Komponenten ohne GL-Handles
  - ExtractSystem/InstanceBuffer/DrawGroups
  - StaticBatch2d und TextMeshCache3d
  - Delta-Instanz-Uploads (`setInstanceTransform`, `slotUpload=`) und
    Pool-Grenzen (`meshGraceFrames`, `evict=`, `maxPoolMeshes`, `maxPoolBytes`,
    `maxInstanceBytes`, `poolBytes=`, `instBytes=`)
  - statische Formen als 3D-Meshes und ECS-`ShapeRenderer`
  - Gruppen-Hinweise der Engine bis in die Draw-Calls (`groupIndexFor()`,
    `addInstance(..., group)`, `GetRender3dDrawRanges()`)
  - Linienstil (`LineStyle`, `LineCap`, `LineJoin`, `miterLimit`, Strichmuster)
    und statische Linien-Meshes (`BuildLineMesh`, `BuildPolylineMesh`,
    `BuildSplineStrokeMesh`)
- Beispiele im README erwaehnen:
  - `sgl_example_2d_ecs`
  - `sgl_example_3d_ecs`

---

## 7. Naechster konkreter Implementierungsschritt

Der Pool ist zeitgesteuert verdichtbar, Assets und 3D-Text laufen persistent
einschliesslich gebackener Schriftdateien, jede Draw-Gruppe traegt Inhaltart,
Draw-Modus und Schattenentscheidung, Kachelebenen sind ein Mesh, Farb-Raster sind
ein Mesh mit Vertex-Farben, dicke 2D-Linien sind MSAA-unabhaengig geglaettet und
duenne Linien sind echte Linien (2.47 bis 2.56). Die offenen Punkte des Plans
sind damit abgearbeitet; uebrig bleiben bewusste Nicht-Aufgaben:

1. `StaticBatch2d::addTilemap` und `addRaster` bauen dieselben Meshes wie der
   3D-Pfad (`BuildTilemapMesh`, `BuildRasterMesh`); zusaetzlich nimmt
   `StaticBatch2d::addMesh` beliebige gebackene Meshes auf.
2. Farb-Raster laufen ueber `ShapeKind3d::Raster`/`BuildRasterMesh` mit
   Vertex-Farben; der 2D-Batch nutzt denselben Builder.
3. Dicke 2D-Linien glaettet der Fragment-Shader ueber `LineStyle::antialias`;
   duenne Linien und statische 3D-Linienmeshes bleiben bei MSAA.
4. Eine eigene `PrimitiveBatch3d`-Klasse ist nicht noetig; die Draw-Gruppen
   trennen Primitive, Form, Mesh-Asset, Text, Textur und Linie bereits.
5. Die direkte Kommandouebernahme der Engine in den Frame ist bewusst nicht
   umgesetzt, weil Hinweis und Renderer-Gruppe deckungsgleich sind.
