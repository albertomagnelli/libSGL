# Rendering-Architektur-Plan

## Statische Geometrie, dynamische Instanzen und ECS/flecs

---

## 1. Ziele

- Unveränderliche/statische Meshes bleiben dauerhaft im GPU-Speicher.
- Instanzanzahl, Transforms und Materialien dürfen sich pro Frame ändern.
- Die Szene wird über ECS/flecs verwaltet.
- Der Renderer bleibt skalierbar: vom einfachen instanced Draw bis zu GPU-driven Indirect Rendering.
- **Genau ein Fenster und ein OpenGL-Kontext.**
- Das Fenster wird global als Handle gehalten und ist die einzige Input-Quelle.
- Klare Trennung von Asset-Lebensdauer, Frame-Lebensdauer und GPU-Ressourcen.

## 2. Grundprinzip: Lebensdauern trennen

| Objekt | Lebensdauer | Ort |
|---|---|---|
| Mesh-Geometrie | Asset-Lebensdauer | GPU-Mesh-Cache, persistent |
| Material | Asset-Lebensdauer | GPU-Material-Cache |
| Instanz (Transform, Material-Override) | Szene/Frame | ECS + InstanceBuffer |
| Draw-Liste | Frame | Extraktionssystem |
| GPU-Puffer/VAOs | Kontext-Lebensdauer | Renderer/Device |

Batches sind nur noch **transiente Draw-Listen** oder entfallen für statische Szenen vollständig. Sie besitzen keine GPU-Ressourcen.

## 3. Fenster- und Kontextstrategie (genau ein Fenster)

- Die Engine hat **genau ein Spielfenster** und **genau einen OpenGL-Kontext**.
- Das Fenster wird beim Start erzeugt und global als Handle gespeichert:
  ```cpp
  CreateMainWindow(1280, 720, "Game");
  Window& window = GetMainWindow();
  ```
- Renderer, Input und ECS-Systeme greifen auf dieses globale Handle zu.
- Es gibt kein `MakeCurrent` zwischen Fenstern, keine Shared Contexts und keine Multi-Context-Verwaltung.
- Vorteile:
  - ein `RenderDevice`
  - ein GPU-Cache
  - eine Input-Quelle
  - keine Kontextwechsel
  - einfachere Lebensdauer
- Editor-/Tool-Fenster sind nicht Teil der Runtime. Falls später nötig, laufen sie als separater Prozess oder bekommen eine eigene, klar getrennte Architektur.

### 3.1 Input-Quelle

- Das Hauptfenster ist die **einzige Quelle** für Tastatur, Maus und Gamepad.
- Das `InputSystem` liest ausschließlich dort.
- Gameplay-Systeme lesen nur den daraus erzeugten `InputState`.
- Es gibt keine direkten Input-Aufrufe verstreut in Gameplay-Systemen.

### 3.2 Rendering

- Ein `RenderDevice` für das Hauptfenster.
- Ein GPU-Cache für Meshes/Materialien/Texturen.
- Ein Kontext, ein `SwapBuffers`.
- Keine Share-Groups, kein Kontext-Refcount.

## 4. Datenmodell (ECS/flecs)

### 4.1 Komponenten

```cpp
struct Transform {
    mat4 local;
    mat4 world;
};

struct MeshRef {
    AssetId mesh;
    AssetId material;
    bool visible{true};
    bool castShadow{true};
};

struct RenderInstance {
    u32 slot;
};

struct StaticRender {};
struct DynamicRender {};
struct RenderDirty {};
```

Optionale Komponenten:

- `MaterialOverride` für per-Instanz-Farben/Faktoren.
- `RenderLayer` / `SortingOrder`.
- `Bounds` / `WorldBounds`.
- `LODGroup` / `LODLevel`.

### 4.2 Asset-Handles statt GPU-Objekten

Komponenten enthalten nur IDs/Handles. Keine VAOs, VBOs, FBOs oder rohen GL-Handles im ECS, weil flecs Komponenten zwischen Archetypen verschiebt und sie kopiert/movet.

## 5. GPU-Ressourcen

### 5.1 GpuMesh

```cpp
struct GpuMesh {
    u32  vao{0};
    u32  vbo{0};
    u32  ebo{0};
    u32  indexCount{0};
    Aabb bounds{};
    u64  revision{0};
};
```

- Wird im einzigen RenderDevice gecacht.
- Wird beim ersten Gebrauch hochgeladen.
- Bleibt unverändert im GPU-Speicher, solange die Mesh-Daten nicht geändert werden.
- Änderungserkennung über Revision oder Datenzeiger/-größe.

### 5.2 GpuMaterial

- Materialien als persistente GPU-Daten.
- Pro Instanz nur Material-ID/Index.
- Bindless Textures, wenn verfügbar.
- Material-Overrides als zusätzliche Instanzdaten.

### 5.3 RenderDevice (ein Kontext)

- Genau ein `RenderDevice` für das Hauptfenster.
- Alle GPU-Caches (Meshes, Instanzen, Materialien, Texturen) hängen an diesem Device.
- Keine Share-Groups, kein Refcount über mehrere Kontexte.
- Ressourcen werden mit dem Device/Fenster freigegeben.

## 6. ECS-Extraktion und Dirty Tracking

### 6.1 Transform-System

- Berechnet `world` aus `local` und `ChildOf`-Hierarchie.
- Kann als flecs-System in einer `TransformPhase` laufen.

### 6.2 Dirty-Markierung

```cpp
world.observer<Transform>("OnTransformChanged")
    .event(flecs::OnSet)
    .each([](flecs::entity e, Transform&) {
        e.add<RenderDirty>();
    });
```

- `OnSet` feuert bei `set`/`modified`.
- Bei mutablem Direktzugriff explizit `entity.modified<Transform>()`.
- Alternativ `query.changed()` / `iter.changed()` für tabellenweise Änderungserkennung (cached Queries).
- `InOut`/`Out`-Annotationen können Dirty-Markierung automatisieren.

### 6.3 Extract-System

- Query: `const Transform`, `const MeshRef`, `const RenderInstance`.
- Nur `RenderDirty` oder dynamische Instanzen werden verarbeitet.
- Schreibt kompakte Instanzdaten in den GPU-Buffer.
- Gruppiert nach Mesh und Material.
- Statische Instanzen werden nach dem ersten Upload nur bei Änderung aktualisiert.

### 6.4 Slot-Verwaltung

- `OnAdd`-Observer: Slot allokieren.
- `OnRemove`-Observer: Slot freigeben.
- Free-List für Slots.
- Dynamische Instanzen kompakt halten (Swap-Remove).
- Statische Slots dürfen stabil bleiben.

## 7. Renderpfade

### 7.1 Stufe 1: Pro Mesh persistenter VBO + Instancing

```text
für jede Mesh/Material-Gruppe:
    binde GpuMesh.VAO
    lade Instanzdaten (Transforms, Material-IDs)
    glDrawElementsInstanced
```

Vorteile:

- einfach
- statische Geometrie persistent
- dynamische Instanzen trivial

Nachteil:

- ein Draw-Call pro Mesh/Material-Gruppe

### 7.2 Stufe 2: Persistenter kombinierter Pool + MultiDrawIndirect

```text
Großer persistenter VBO/EBO
  - statische Meshes einmal anhängen
  - Offsets/BaseVertex pro Mesh

Dynamischer InstanceBuffer
  - Transforms
  - Material-IDs
  - Mesh-IDs

Renderer:
  - Culling
  - Indirect-Commands
  - glMultiDrawElementsIndirect
```

Vorteile:

- wenige Draw-Calls
- statische Vertices bleiben dauerhaft im VRAM
- Instanzanzahl/Transforms/Materialien pro Frame änderbar

Nachteile:

- Arena-/Free-List-Allocator
- Meshes hinzufügen/entfernen/defragmentieren
- komplexer

### 7.3 Stufe 3: GPU-driven

- Instanzen in SSBO.
- Compute-Shader: Culling, LOD, Command-Erzeugung.
- Indirect Draw Count aus GPU-Buffer.
- Materialien/Mesh-Infos per SSBO/Bindless.
- Nur geänderte Instanzdaten werden hochgeladen.

Vorteile:

- maximal skalierbar
- minimale CPU-Last

Nachteile:

- höchste Komplexität
- schwieriger zu debuggen

### 7.4 Entscheidungskriterien

- Wenige große Meshes → Stufe 1.
- Viele Meshes/Instanzen → Stufe 2.
- Sehr große Szenen, GPU-Culling nötig → Stufe 3.

## 8. Flecs-Integration im Detail

### 8.1 Queries und Archetypen

- flecs speichert Entities archetypweise; Queries liefern zusammenhängende Arrays.
- Für Extraktion `query.each` oder `query.chunk` nutzen.
- `query_builder` mit `with<StaticRender>()`, `without<Hidden>()`.
- Cached Queries für `changed()`.

### 8.2 Observer

- `OnAdd` / `OnRemove`: Slot-Allokation, GPU-Ressourcen-Refcount.
- `OnSet`: Dirty-Markierung.
- Observer sollten keine schweren Renderarbeiten machen; nur Flags/Slots.

### 8.3 Defer

- `world.defer_begin()` / `defer_end()` für Massenänderungen.
- Verhindert ständige Archetyp-Wechsel.
- Besonders beim Spawnen/Despawning vieler Entities.

### 8.4 Prefabs / IsA

- Mesh-/Material-Konfiguration als Prefab.
- Instanzen erben per `IsA`.
- Overrides nur für Transform/Material, die sich unterscheiden.

### 8.5 ChildOf und Hierarchie

- Szenengraph über `ChildOf`.
- World-Transforms im Transform-System berechnen.
- Cascade-Queries für tiefe Hierarchien.

### 8.6 Pipelines und Phasen

Empfohlene Phasen:

1. `InputPhase`
2. `GameplayPhase`
3. `TransformPhase`
4. `ExtractPhase`
5. `CullPhase`
6. `RenderPhase`

### 8.7 Multithreading

- Extract/Culling können `multi_threaded` laufen.
- GPU-Upload und GL-Calls bleiben auf dem Render-Thread.
- Keine strukturellen ECS-Änderungen während multithreaded Iteration; `defer` nutzen.

### 8.8 Debugging

- flecs REST/Explorer für Entity-/Komponenten-Inspektion.
- Render-Debug-Ansicht: Draw-Calls, Instanzanzahl, sichtbare Entities.

## 9. Single-Window-Architektur

### 9.1 Globales Fenster-Handle

- Das Fenster wird einmal erzeugt und global gespeichert.
- Zugriff nur über `GetMainWindow()`.
- Kein Fensterzeiger in ECS-Komponenten.
- Lebensdauer: Fenster → RenderDevice → ECS-World.

### 9.2 Input

- Das Fenster ist die **einzige Input-Quelle**.
- Tastatur, Maus und Gamepad werden dort gelesen.
- Das `InputSystem` übersetzt sie in `InputState`.
- Gameplay-Systeme lesen nur `InputState`.

### 9.3 Rendering

- Ein `RenderDevice` für das Fenster.
- Ein GPU-Cache.
- Ein Kontext, ein `SwapBuffers`.
- Resize/DPI kommen ausschließlich vom Hauptfenster.

## 10. Migrationsplan

### Phase 1: GPU-Mesh-Cache + Instanzbuffer

- `GpuMesh`-Cache für den einen Kontext.
- Persistente VBO/EBO/VAOs.
- Dynamischer InstanceBuffer mit RingBuffer/SSBO.
- Per-Mesh instanced Draws.
- Akzeptanz: statische Meshes werden nur einmal hochgeladen; Transforms/Materialien pro Frame änderbar.

### Phase 2: ECS-Extraktion

- Komponenten `Transform`, `MeshRef`, `RenderInstance`, `StaticRender`, `DynamicRender`, `RenderDirty`.
- Transform-System.
- Dirty-Observer.
- Extract-System.
- Slot-Verwaltung.
- Akzeptanz: Szenenänderungen aktualisieren nur betroffene Instanzen.

### Phase 3: Text-/Dynamic-Mesh-Cache

- Text-Meshes nach `(Font, Text, Size, Depth, Quality)` cachen.
- Persistente Meshes für statischen Text.
- Akzeptanz: statischer Text löst keinen Pool-Rebuild pro Frame aus.

### Phase 4: Material-Buffer und Sortierung

- Materialien als GPU-Array.
- Per-Instanz Material-ID/Override.
- Opaque/Transparent getrennt sortieren.
- Akzeptanz: keine Uniform-Updates pro Instanz.

### Phase 5: Persistenter kombinierter Pool + Indirect (optional)

- Geometrie-Pool mit Allocator.
- MultiDrawIndirect.
- Nur wenn Draw-Calls zum Flaschenhals werden.

### Phase 6: GPU-driven (optional)

- Compute-Culling.
- Indirect Count.
- LOD.
- Nur bei sehr großen Szenen.

## 11. Tests und Validierung

- Unit-Tests:
  - Slot-Allokation/Freigabe
  - Dirty-Tracking
  - GpuMesh-Cache-Invalidierung
  - Material-Buffer-Indexing
- Headless-Render-Tests:
  - statische Mesh wird einmal hochgeladen
  - Transform-Änderung ändert nur Instanzdaten
  - Material-Änderung ändert nur Materialdaten
- Metriken:
  - Draw-Calls/Frame
  - Buffer-Uploads/Frame (Bytes)
  - GPU-Speicher
  - Frame-Zeit
- Single-Window-Smoke-Test:
  - Fenster erzeugen
  - Input verarbeiten
  - 2D/3D + HUD rendern

## 12. Risiken und Fallstricke

- GL-Objekte in ECS-Komponenten.
- Rohe Zeiger auf Komponenten über Frames halten (Archetyp-Wechsel).
- Änderungen an `Transform&` ohne `modified` → Dirty-Tracking greift nicht.
- Entities während multithreaded Iteration erzeugen/löschen.
- Ein Draw-Call pro Entity.
- Statische/dynamische Instanzen im selben Buffer.
- Kompletten InstanceBuffer neu schreiben, obwohl nur wenige Änderungen.
- Fenster-Handle in ECS-Komponenten speichern; nur Systeme dürfen darauf zugreifen.
- Input verstreut in Gameplay-Systemen lesen statt zentral im `InputSystem`.
- Mehrere Kontexte einführen, obwohl ein Fenster reicht.
- Overengineering: Stufe 2/3 erst nach Messungen.

## 13. Offene Entscheidungen

1. Start mit Stufe 1 (per-Mesh) oder direkt Stufe 2 (Pool + Indirect)?
2. Sollen Materialien als Array/SSBO oder als Bindless-Texturen plus Material-Buffer umgesetzt werden?
3. Text-Meshes cachen oder als persistente Mesh-Assets außerhalb des Batches halten?
4. Skinning/Morph-Targets: separater dynamischer Mesh-Pfad nötig?
5. Soll die ECS-Szene vollständig retained sein oder Batches für dynamische Objekte bleiben?
6. API-Stil: `RenderScene`-Objekt vs. freie Systeme vs. `Renderer`-Klasse?
7. Wie wird das globale Fenster-Handle bereitgestellt: freie Funktion `GetMainWindow()` oder Service/Singleton?

## 14. Empfohlene Reihenfolge

1. GpuMesh-Cache + persistente VBO/EBO/VAOs.
2. Dynamischer InstanceBuffer.
3. Per-Mesh instanced Draws.
4. ECS-Komponenten + Extract-System + Dirty Tracking.
5. Statische/dynamische Instanzpfade trennen.
6. Text-Mesh-Cache.
7. Material-Buffer/Sortierung.
8. Bei Bedarf: persistenter Pool + MultiDrawIndirect.
9. Bei Bedarf: GPU-Culling/GPU-driven.

Damit sind die Anforderungen von Anfang an erfüllt, ohne sofort die Komplexität eines voll GPU-driven Renderers zu benötigen.

---

# Teil II: Draw-API, Linien/Splines und ECS-Systeme

## 15. Fenster- und Kontextentscheidung (final)

- **Genau ein Fenster, genau ein OpenGL-Kontext.**
- Das Fenster wird beim Start erzeugt und global gehalten:
  ```cpp
  CreateMainWindow(1280, 720, "Game");
  Window& window = GetMainWindow();
  ```
- Alle Systeme greifen auf dieses globale Handle zu.
- Das `InputSystem` ist die **einzige Stelle**, die Tastatur, Maus und Gamepad liest.
- Renderer und GPU-Caches sind nicht multi-context-fähig; sie gehören zu diesem einen Fenster.
- Es gibt keine Shared Contexts, kein `MakeCurrent`-Switching und keine Multi-Window-Verwaltung.
- Editor-/Tool-Fenster sind nicht Teil der Runtime.

## 16. Draw-API-Klassifikation

Jede vorhandene Zeichenfunktion bleibt erhalten, wird aber einem Pfad zugeordnet.

| Funktion | Kategorie | Pfad |
|---|---|---|
| `DrawRectangle`, `DrawRectangleRounded` | 2D-Fill, prozedural | `ShapeBatch2d` (transient) |
| `DrawCircle`, `DrawEllipse` | 2D-Fill, prozedural | `ShapeBatch2d` |
| `DrawTriangle`, `DrawPolygon`, `DrawPolygon` mit Holes | 2D-Fill, prozedural | `ShapeBatch2d` |
| `DrawRectangleLines`, `DrawCircleLines`, `DrawEllipseLines` | 2D-Outline | `LineBatch2d` |
| `DrawTriangleLines`, `DrawPolygonLines` | 2D-Outline | `LineBatch2d` |
| `DrawLine`, `DrawPolyline` | Linien | `LineBatch2d` |
| `DrawBezierSpline`, `DrawCatmullRomSpline` | Splines | flatten → `LineBatch2d` |
| `DrawTexture`, `DrawSprite` | Textured Quads | `TexturedBatch2d` |
| `DrawText(Font)` | Bitmap/SDF/MSDF-Text | `TextBatch2d` |
| `DrawText(Font3d)` | 3D-Text-Mesh | Text-Mesh-Cache / `MeshBatch3d` |
| `DrawPlane`, `DrawCube`, `DrawBox` | 3D-Primitive | `PrimitiveCache3d` → `PrimitiveBatch3d` |
| `DrawSphere`, `DrawCone`, `DrawCylinder` | 3D-Primitive | `PrimitiveCache3d` |
| `DrawPyramid`, `DrawTorus`, `DrawKnot`, `DrawTetrahedron` | 3D-Primitive | `PrimitiveCache3d` |
| `DrawMesh(mesh, transform[, material])` | 3D-Mesh | `GpuMesh`-Cache → `MeshBatch3d` |
| Debug-Linien/-Formen | Debug | `DebugLineBatch` / `DebugShapeBatch` |

### 16.1 Statisches Baking

Für unveränderliche Formen gibt es Builder, die ein `Mesh` erzeugen:

```cpp
Mesh BuildRectangleMesh(...);
Mesh BuildRoundedRectMesh(...);
Mesh BuildCircleMesh(...);
Mesh BuildEllipseMesh(...);
Mesh BuildTriangleMesh(...);
Mesh BuildPolygonMesh(...);
Mesh BuildLineMesh(...);
Mesh BuildPolylineMesh(...);
Mesh BuildBezierSplineMesh(...);
Mesh BuildCatmullRomSplineMesh(...);
```

Ablauf:

1. Builder erzeugt CPU-Mesh.
2. `AssetRegistry`/Renderer lädt es in den `GpuMesh`-Cache.
3. Das Mesh bleibt dauerhaft im VRAM.
4. Instanzen ändern nur Transform/Material pro Frame.

### 16.2 Renderer-Batch-Typen

```text
Immediate2d
  - ShapeBatch2d      (untextured triangles)
  - LineBatch2d       (lines/polylines/splines)
  - TexturedBatch2d   (sprites/textures)
  - TextBatch2d       (Bitmap/SDF/MSDF)

Primitive3d
  - PrimitiveBatch3d  (Cube/Sphere/...-Instanzen)
  - MeshBatch3d       (allgemeine Mesh-Instanzen)

Debug
  - DebugLineBatch
  - DebugShapeBatch
```

Jeder Batch-Typ hat einen eigenen Vertex-/Index-RingBuffer und Pipeline-State.

## 17. Linien und Splines

### 17.1 Dynamische Linien

- Linie → Quads/Triangles expandieren.
- Polyline → Segmente + Joins/Caps.
- Spline → Polyline flatten → Linienexpansion.
- Ziel: `LineBatch2d` (RingBuffer, pro Frame).

### 17.2 Statische Linien

- `BuildLineMesh` / `BuildPolylineMesh` / `BuildSplineMesh`.
- Einmal hochladen, persistent zeichnen.
- Ideal für Level-Umrisse, Straßen, statische Gizmos.

### 17.3 Viele dynamische Linien

- Instanzierte Segmente:
  - Basisquad
  - pro Segment `p0`, `p1`, Breite, Farbe, Flags
  - Vertex-Shader expandiert
  - Fragment-Shader für AA
- Pro Frame nur Instanzdaten aktualisieren.

### 17.4 LineStyle

```cpp
struct LineStyle {
    f32 width{1.0f};
    LineCap cap{LineCap::Butt};
    LineJoin join{LineJoin::Miter};
    f32 miterLimit{4.0f};
    bool antialias{true};
    bool dashed{false};
    f32 dashLength{8.0f};
    f32 gapLength{4.0f};
};
```

## 18. ECS-Systeme

### 18.1 Systemphasen

| System | Phase | Aufgabe |
|---|---|---|
| `InputSystem` | `PreUpdate` | Rohinput → `InputState` |
| `CameraSystem` | `OnUpdate` | Kamera aus `InputState` |
| `PlayerMovementSystem` | `OnUpdate` | Bewegung aus `InputState` |
| `AnimationSystem` | `OnUpdate` | Animationen |
| `ExtractSystem` | `PostUpdate` | Instanzdaten/Queries sammeln |
| `RenderSystem` | `PostUpdate`/`RenderPhase` | Zeichnen |
| `HudSystem` | Render | HUD in `Immediate2d` |

### 18.2 InputSystem

Aufgabe:

- Rohinput **ausschließlich** aus dem globalen Hauptfenster lesen.
- Tastatur, Maus und Gamepad in einen ECS-Singleton `InputState` schreiben.
- Keine Spiellogik, kein Rendering.
- Keine direkten Input-Aufrufe in Gameplay-Systemen.

```cpp
world.set<InputState>({});

world.system("InputSystem")
    .kind(flecs::PreUpdate)
    .run([](flecs::iter& it) {
        InputState& input = it.world().get_mut<InputState>();
        const Window& window = GetMainWindow();

        input.move = {
            (window.isKeyDown(Key::D) ? 1.0f : 0.0f) -
                (window.isKeyDown(Key::A) ? 1.0f : 0.0f),
            (window.isKeyDown(Key::S) ? 1.0f : 0.0f) -
                (window.isKeyDown(Key::W) ? 1.0f : 0.0f)
        };

        input.look      = window.getMouseDelta();
        input.fire      = window.isKeyDown(Key::Space);
        input.quit      = window.isKeyPressed(Key::Escape);
        input.gamepad   = window.getGamepadState(0);
    });
```

Vorteile:

- Eine einzige Input-Quelle: das Hauptfenster.
- Rebinding/Input-Mapping kann zentral ergänzt werden.
- Gameplay-Systeme lesen nur `InputState`.
- Tests können `InputState` direkt setzen.
- Kein verstreutes `IsKeyDown` in der Spiellogik.

### 18.3 RenderSystem

Aufgabe:

- Queries ausführen.
- Statische/dynamische Instanzen unterscheiden.
- HUD zeichnen.
- GPU-Uploads nur für Frame-Daten.

Als Klasse:

```cpp
class RenderSystem2d {
public:
    RenderSystem2d(Renderer& renderer, Immediate2d& hud, FontId font,
                   StaticBatch2d& level, flecs::world& world);
    void render(flecs::world& world);
};
```

Oder als flecs-System in einer `RenderPhase` mit `RenderContext`-Singleton:

```cpp
struct RenderContext {
    Renderer*    renderer;
    Immediate2d* hud;
    FontId       font;
    flecs::entity camera;
};

world.set<RenderContext>({&renderer, &hud, uiFont, cameraEntity});

auto renderPhase = world.entity("RenderPhase")
    .add(flecs::Phase)
    .depends_on(flecs::PostUpdate);

world.system<RenderContext>("RenderSystem3d")
    .kind(renderPhase)
    .each([](RenderContext& ctx) {
        // Queries cachen, nicht pro Frame bauen
        // ctx.renderer->beginFrame(...)
        // draw static / dynamic
        // HUD
        // ctx.renderer->present();
    });
```

### 18.4 HUD

- HUD ist **immer transient**.
- `Immediate2d` schreibt Text/Formen in RingBuffer.
- Gruppierung nach:
  - Font-Art (Bitmap/SDF/MSDF)
  - Textur/Bindless-Handle
  - Blend-/Depth-State
- Statisches HUD kann optional als `StaticBatch2d` gebacken werden.

### 18.5 Dirty Tracking

- `InputState` ändert sich jeden Frame.
- `Transform`/`MeshRef`-Änderungen markieren `RenderDirty` über `OnSet`/`modified`.
- `StaticRender`-Instanzen werden nur bei Dirty neu geschrieben.
- `DynamicRender`-Instanzen werden pro Frame geschrieben.

## 19. Beispiel: 2D-Game mit HUD

```cpp
#include <sgl/sgl.hpp>
using namespace sgl;

struct InputState {
    vec2 move{0.0f};
    bool fire{false};
    bool quit{false};
};

struct PlayerController {
    f32 speed{220.0f};
};

struct Health {
    f32 value{100.0f};
};

class RenderSystem2d {
public:
    RenderSystem2d(Renderer& renderer, Immediate2d& hud, FontId font,
                   StaticBatch2d& level, flecs::world& world)
        : m_renderer(renderer),
          m_hud(hud),
          m_font(font),
          m_level(level),
          m_sprites(world.query<const Transform2d, const SpriteRenderer>()) {}

    void render(flecs::world& world) {
        const InputState& input = world.get<InputState>();

        m_renderer.beginFrame();
        m_renderer.clear(Color{20, 24, 32, 255});

        m_renderer.draw(m_level);
        m_renderer.drawSprites(m_sprites);

        m_hud.text(m_font, "WASD = Move", {20, 20}, 16.0f, WHITE);
        m_hud.text(m_font, input.quit ? "Closing..." : "ESC = Quit",
                   {20, 44}, 14.0f, GRAY);
        m_hud.bar({20, 72, 200, 12}, 0.65f, GREEN);

        m_renderer.draw(m_hud);
        m_renderer.present();
    }

private:
    Renderer&         m_renderer;
    Immediate2d&      m_hud;
    FontId            m_font;
    StaticBatch2d&    m_level;
    flecs::query<const Transform2d, const SpriteRenderer> m_sprites;
};

int main() {
    CreateMainWindow(1280, 720, "2D Game");
    Window& window = GetMainWindow();

    Renderer      renderer(window);
    AssetRegistry assets(renderer);
    flecs::world  world;

    world.set<InputState>({});

    auto playerTex = assets.loadTexture("textures/player.png");
    auto tileTex   = assets.loadTexture("textures/tiles.png");
    auto uiFont    = assets.loadFont(GetDefaultFontData(),
                                     FontKind::Msdf, 32.0f);

    StaticBatch2d level;
    level.addTilemap(tileTex, 32.0f, mapData, 40, 20);
    level.build();

    world.entity("Player")
        .set<Transform2d>({.position = {100.0f, 100.0f}})
        .set<SpriteRenderer>({playerTex, {}, WHITE, true})
        .set<PlayerController>({})
        .set<Health>({100.0f});

    world.system("InputSystem")
        .kind(flecs::PreUpdate)
        .run([](flecs::iter& it) {
            InputState& input = it.world().get_mut<InputState>();
            const Window& window = GetMainWindow();

            input.move = {
                (window.isKeyDown(Key::D) ? 1.0f : 0.0f) -
                    (window.isKeyDown(Key::A) ? 1.0f : 0.0f),
                (window.isKeyDown(Key::S) ? 1.0f : 0.0f) -
                    (window.isKeyDown(Key::W) ? 1.0f : 0.0f)
            };
            input.fire = window.isKeyDown(Key::Space);
            input.quit = window.isKeyPressed(Key::Escape);
        });

    flecs::world* worldPtr = &world;
    world.system<Transform2d, const PlayerController>("PlayerMovement")
        .kind(flecs::OnUpdate)
        .each([worldPtr](flecs::entity, Transform2d& transform,
                         const PlayerController& controller) {
            const InputState& input = worldPtr->get<InputState>();
            if (glm::length(input.move) > 0.0f) {
                transform.position +=
                    glm::normalize(input.move) * controller.speed * DeltaTime();
            }
        });

    Immediate2d hud;
    RenderSystem2d renderSystem(renderer, hud, uiFont, level, world);

    while (!window.isCloseRequested()) {
        PollEvents();
        world.progress();

        if (world.get<InputState>().quit) {
            window.setCloseRequested(true);
        }

        renderSystem.render(world);
    }
}
```

**Persistent:** Tilemap, Texturen, Font-Atlas.  
**Dynamisch:** Spieler-Transform, Sprite-Instanzen, HUD.  
**GPU-Upload:** nur Instanzdaten und HUD-Quads.  
**Ein Fenster:** globales `GetMainWindow()`-Handle, eine Input-Quelle.

## 20. Beispiel: 3D-Game mit HUD

```cpp
#include <sgl/sgl.hpp>
using namespace sgl;

struct InputState {
    vec2 move{0.0f};
    vec2 look{0.0f};
    bool quit{false};
};

struct PlayerController {
    f32 speed{6.0f};
};

struct CameraController {
    f32 speed{2.0f};
    f32 sensitivity{0.15f};
};

struct Health {
    f32 value{100.0f};
};

class RenderSystem3d {
public:
    RenderSystem3d(Renderer& renderer, Immediate2d& hud, FontId font,
                   flecs::entity camera, flecs::world& world)
        : m_renderer(renderer),
          m_hud(hud),
          m_font(font),
          m_camera(camera),
          m_staticMeshes(
              world.query_builder<const Transform3d, const MeshRenderer>()
                  .with<StaticRender>()
                  .build()),
          m_dynamicMeshes(
              world.query_builder<const Transform3d, const MeshRenderer>()
                  .with<DynamicRender>()
                  .build()) {}

    void render(flecs::world& world) {
        const Camera3d& camera = m_camera.get<Camera3d>();
        const InputState& input = world.get<InputState>();

        m_renderer.beginFrame(camera);
        m_renderer.clear(Color{40, 48, 60, 255});

        m_renderer.drawStatic(m_staticMeshes);
        m_renderer.drawInstances(m_dynamicMeshes);

        m_renderer.end3d();

        m_renderer.begin2d();
        m_hud.text(m_font, "HP: 100", {20, 20}, 18.0f, WHITE);
        m_hud.text(m_font, "WASD = Move  Arrows = Look", {20, 44}, 14.0f, GRAY);
        m_hud.text(m_font, input.quit ? "Closing..." : "ESC = Quit",
                   {20, 66}, 14.0f, GRAY);
        m_renderer.draw(m_hud);
        m_renderer.end2d();

        m_renderer.present();
    }

private:
    Renderer&      m_renderer;
    Immediate2d&   m_hud;
    FontId         m_font;
    flecs::entity  m_camera;
    flecs::query<const Transform3d, const MeshRenderer> m_staticMeshes;
    flecs::query<const Transform3d, const MeshRenderer> m_dynamicMeshes;
};

int main() {
    CreateMainWindow(1280, 720, "3D Game");
    Window& window = GetMainWindow();

    Renderer      renderer(window);
    AssetRegistry assets(renderer);
    flecs::world  world;

    world.set<InputState>({});

    auto levelMesh  = assets.loadMesh("models/level.glb");
    auto playerMesh = assets.loadMesh("models/player.glb");
    auto cubeMesh   = assets.loadPrimitive(Primitive::Cube);
    auto uiFont     = assets.loadFont(GetDefaultFontData(),
                                      FontKind::Msdf, 32.0f);

    auto cameraEntity = world.entity("Camera")
        .set<Camera3d>({
            .position = {0.0f, 2.0f, 6.0f},
            .target   = {0.0f, 1.0f, 0.0f}
        })
        .set<CameraController>({});

    world.entity("Level")
        .set<Transform3d>({})
        .set<MeshRenderer>({levelMesh, nullptr})
        .add<StaticRender>();

    auto player = world.entity("Player")
        .set<Transform3d>({.position = {0.0f, 0.0f, 0.0f}})
        .set<MeshRenderer>({playerMesh, nullptr})
        .set<PlayerController>({})
        .set<Health>({100.0f})
        .add<DynamicRender>();

    for (int i = 0; i < 500; ++i) {
        world.entity()
            .set<Transform3d>({.position = RandomCubePosition()})
            .set<MeshRenderer>({cubeMesh, nullptr})
            .add<DynamicRender>();
    }

    world.system("InputSystem")
        .kind(flecs::PreUpdate)
        .run([](flecs::iter& it) {
            InputState& input = it.world().get_mut<InputState>();
            const Window& window = GetMainWindow();

            input.move = {
                (window.isKeyDown(Key::D) ? 1.0f : 0.0f) -
                    (window.isKeyDown(Key::A) ? 1.0f : 0.0f),
                (window.isKeyDown(Key::S) ? 1.0f : 0.0f) -
                    (window.isKeyDown(Key::W) ? 1.0f : 0.0f)
            };
            input.look = {
                (window.isKeyDown(Key::Right) ? 1.0f : 0.0f) -
                    (window.isKeyDown(Key::Left) ? 1.0f : 0.0f),
                (window.isKeyDown(Key::Down) ? 1.0f : 0.0f) -
                    (window.isKeyDown(Key::Up) ? 1.0f : 0.0f)
            };
            input.quit = window.isKeyPressed(Key::Escape);
        });

    flecs::world* worldPtr = &world;
    world.system<Camera3d, const CameraController>("CameraSystem")
        .kind(flecs::OnUpdate)
        .each([worldPtr](flecs::entity, Camera3d& camera,
                         const CameraController& controller) {
            const InputState& input = worldPtr->get<InputState>();
            camera.yaw += input.look.x * controller.sensitivity;
            camera.pitch += input.look.y * controller.sensitivity;
            camera.pitch = glm::clamp(camera.pitch, -89.0f, 89.0f);
        });

    world.system<Transform3d, const PlayerController>("PlayerMovement")
        .kind(flecs::OnUpdate)
        .each([worldPtr](flecs::entity, Transform3d& transform,
                         const PlayerController& controller) {
            const InputState& input = worldPtr->get<InputState>();
            if (glm::length(input.move) > 0.0f) {
                const vec3 forward = worldPtr->get<Camera3d>().forwardXZ();
                const vec3 right   = worldPtr->get<Camera3d>().rightXZ();
                const vec3 direction =
                    glm::normalize(forward * input.move.y +
                                   right * input.move.x);
                transform.position += direction * controller.speed * DeltaTime();
            }
        });

    Immediate2d hud;
    RenderSystem3d renderSystem(renderer, hud, uiFont, cameraEntity, world);

    while (!window.isCloseRequested()) {
        PollEvents();
        world.progress();

        if (world.get<InputState>().quit) {
            window.setCloseRequested(true);
        }

        renderSystem.render(world);
    }
}
```

**Persistent:** Level-Mesh, Player-Mesh, Cube-Primitive, Font-Atlas.  
**Dynamisch:** Player-Transform, 500 Cube-Instanzen, HUD.  
**GPU-Upload:** Instanzdaten und HUD.  
**Ein Fenster:** globales `GetMainWindow()`-Handle, eine Input-Quelle.

## 21. Optional: RenderSystem als flecs-System

```cpp
struct RenderContext {
    Renderer*    renderer;
    Immediate2d* hud;
    FontId       font;
    flecs::entity camera;
};

world.set<RenderContext>({&renderer, &hud, uiFont, cameraEntity});

auto renderPhase = world.entity("RenderPhase")
    .add(flecs::Phase)
    .depends_on(flecs::PostUpdate);

world.system<RenderContext>("RenderSystem3d")
    .kind(renderPhase)
    .each([](RenderContext& ctx) {
        // Queries im Context cachen
        // ctx.renderer->beginFrame(...)
        // draw static / dynamic
        // HUD
        // ctx.renderer->present();
    });
```

Dann bleibt in `main` nur:

```cpp
while (!GetMainWindow().isCloseRequested()) {
    PollEvents();
    world.progress(); // Input → Gameplay → RenderPhase
}
```

## 22. Umsetzungs-Checkliste

1. `GpuMesh`-Cache für den einen Kontext.
2. `InstanceBuffer` für dynamische Instanzen.
3. `StaticBatch2d`/`StaticBatch3d` für gebackene Geometrie.
4. `Immediate2d` mit Shape-/Line-/Textured-/Text-Batches.
5. Builder für statische 2D-Formen/Linien/Splines.
6. `PrimitiveCache3d` für 3D-Primitive.
7. ECS-Komponenten: `Transform`, `MeshRef`, `SpriteRenderer`, `Health`, `InputState`.
8. Globales Fenster-Handle `GetMainWindow()`.
9. `InputSystem` in `PreUpdate`; liest ausschließlich aus dem Hauptfenster.
10. `CameraSystem`/`PlayerMovementSystem` in `OnUpdate`.
11. `RenderSystem` in `PostUpdate` oder eigener `RenderPhase`.
12. `RenderDirty`/`OnSet` für statische Änderungen.
13. Text-Mesh-Cache für `Font3d`.
14. Opaque/Transparent-Sortierung.
15. Tests: persistente Meshes werden nicht neu hochgeladen; nur Instanzen/HUD ändern sich.
16. Single-Window-Smoke-Test: Input → 2D/3D → HUD.

---

# Teil III: Umsetzungsaufgaben

Die Aufgaben sind bewusst klein gehalten. Jede Aufgabe soll in sich abgeschlossen, testbar und unabhängig reviewbar sein.

**Größen:**
- **S** = ca. 0,5 Tag
- **M** = ca. 1–2 Tage
- **L** = ca. 3–5 Tage

**Leitplanken für alle Aufgaben:**
- Keine GL-Objekte in ECS-Komponenten.
- Renderer/GPU-Caches gehören zum einen Hauptfenster-Kontext.
- Statische Geometrie wird nie pro Frame neu hochgeladen.
- Dynamische Daten nur über InstanceBuffer/RingBuffer.
- Jede Aufgabe bekommt Akzeptanzkriterien und einen kleinen Test.

---

## Meilenstein 0: Grundlagen

### T01 – Ownership- und Lifetime-Regeln dokumentieren
**Ziel:** Klare Regeln, wer welche GPU-/CPU-Ressource besitzt und wie lange.

**Schritte:**
1. Tabelle anlegen: Asset, Instanz, Draw-Liste, Fenster, GPU-Cache.
2. Regeln für Zerstörung/Refcount festhalten.
3. Festschreiben: genau ein Fenster, ein Kontext, ein RenderDevice.
4. Festschreiben: Fenster-Handle global, aber nicht in ECS-Komponenten.

**Akzeptanz:** Dokument liegt im Plan; kein Code betroffen.  
**Abhängig von:** –  
**Größe:** S

**Status:** umgesetzt. Die Ownership-Regeln sind in diesem Plan und in den
Implementierungsnotizen festgehalten: genau ein Fenster, ein Kontext, ein
RenderDevice pro Kontext; das Fenster-Handle ist global (`GetMainWindow()`) und
in keiner ECS-Komponente; Assets leben als `shared_ptr` in der Szene,
GPU-Ressourcen besitzt der Renderer.

### T02 – Asset-Handle-Typen und Registry-Skeleton
**Ziel:** Stabile IDs für Meshes, Materialien, Texturen, Fonts.

**Schritte:**
1. `AssetId`/Handle-Typen definieren.
2. Leere `AssetRegistry` mit `add/find/remove`.
3. Refcount oder Generationen einbauen.

**Akzeptanz:** Handles sind kopierbar, Registry findet Assets, entfernte Assets liefern ungültige Handles.  
**Abhängig von:** T01  
**Größe:** S

**Status:** umgesetzt. `sgl/AssetRegistry.hpp` liefert `AssetId` mit Generation,
`AssetHandle<T>`, `AssetIdHash` und die Registry mit `add`/`contains`/`remove`/
`name`; entfernte Handles bleiben ungueltig (`tests/test_asset_registry.cpp`).

### T03 – RenderDevice/Context-Skeleton
**Ziel:** Ein einziges RenderDevice für das Hauptfenster.

**Schritte:**
1. `RenderDevice` für den einen OpenGL-Kontext.
2. Platzhalter für `GpuMeshCache`, `InstanceBuffer`, `MaterialBuffer`.
3. Lebensdauer an das Fenster binden.
4. Globales Fenster-Handle `GetMainWindow()` bereitstellen.

**Akzeptanz:** Fenster erzeugen, RenderDevice erzeugen, sauber zerstören.  
**Abhängig von:** T01  
**Größe:** S

**Status:** umgesetzt. `Render3dDevice` und `Render2dDevice` haengen an einem
OpenGL-Kontext (Geruete-Map nach Kontext), `App` fuehrt Fenster und Geraete, und
`CreateMainWindow()`/`GetMainWindow()`/`DestroyMainWindow()` verwalten das globale
Handle; `Terminate()` zerstoesert das Hauptfenster vor der Plattform-
Terminierung.

---

## Meilenstein 1: Persistente Geometrie und dynamische Instanzen

### T04 – GpuMesh-Struktur und Cache
**Ziel:** Einmal hochgeladene Meshes dauerhaft im VRAM halten.

**Schritte:**
1. `GpuMesh { vao, vbo, ebo, indexCount, bounds, revision }`.
2. `unordered_map<AssetId, GpuMesh>` im RenderDevice.
3. Lazy Upload beim ersten Zeichnen.

**Akzeptanz:** Zweites Zeichnen desselben Meshes erzeugt keinen neuen Upload.  
**Abhängig von:** T02, T03  
**Größe:** S

**Status:** umgesetzt. `Render3dDevice` fuehrt `GeometryPool3d` mit `GpuMesh3d`-Eintraegen (Range, Revision, Bounds, AssetId, `lastUse`), CPU-Spiegeln und Kapazitaeten. Der Pool waechst inkrementell, Karenzzeit (`meshGraceFrames`) und Obergrenze (`maxPoolMeshes`) begrenzen ihn, der AssetId-Index `byAsset` findet Eintraege nach einem Objektumzug wieder.

### T05 – Mesh-Upload und Invalidierung
**Ziel:** Meshes hochladen und bei Datenänderung gezielt neu uploaden.

**Schritte:**
1. `UploadMesh(AssetId)` implementieren.
2. Revision/Datenzeiger prüfen.
3. Nur geändertes Mesh neu hochladen.

**Akzeptanz:** Unveränderte Meshes bleiben unangetastet; geändertes Mesh wird aktualisiert.  
**Abhängig von:** T04  
**Größe:** M

**Status:** umgesetzt. `EnsureMeshes()` haengt neue Meshes in freien Pufferbereich an (`geometryPoolAppends`), laedt geaenderte Meshes nur in ihrer eigenen Range neu (`geometryPoolUpdates`) und entfernt ungenutzte Ranges nach der Karenzzeit bzw. der Obergrenze (`geometryPoolEvictions`).

### T06 – Instance-Record und Layout
**Ziel:** Kompaktes Datenlayout für dynamische Instanzen.

**Schritte:**
1. `Instance { mat4 transform; u32 meshIndex; u32 materialIndex; u32 flags; }`.
2. Layout für SSBO/Vertex-Attribute festlegen.
3. CPU-/GPU-Größen dokumentieren.

**Akzeptanz:** Instanz kann Transform + Mesh + Material abbilden.  
**Abhängig von:** T02  
**Größe:** S

**Status:** umgesetzt. `RenderInstanceRecord` (Transform, Mesh-/Material-Zeiger,
AssetIds, Flags, Slot) und `Batch3d::Instance` bilden Transform + Mesh + Material
ab; die GPU-Layouts der Instanz-SSBOs sind in den Notizen dokumentiert.

### T07 – Dynamischer InstanceBuffer
**Ziel:** Instanzdaten pro Frame hochladen, ohne Geometrie anzufassen.

**Schritte:**
1. RingBuffer oder persistent gemappten Buffer anlegen.
2. 3 Slots für Triple Buffering.
3. Upload nur der tatsächlich genutzten Daten.

**Akzeptanz:** 1.000 Instanzen ändern sich pro Frame, ohne Mesh-Upload.  
**Abhängig von:** T06  
**Größe:** M

**Status:** umgesetzt. Instanzen laufen ueber die Ring-Slots von `Batch3d` und zusaetzlich ueber persistente Instanz-SSBOs. Ein unveraendertes Frame-Layout ueberspringt den Upload (`instanceUploadSkips`); aendert sich nur eine Instanz, schreibt `UploadInstanceDelta()` nur diese Matrix (`instanceSlotUploads`).

### T08 – Draw-Gruppen-Builder
**Ziel:** Instanzen nach Mesh und Material gruppieren.

**Schritte:**
1. Gruppierung nach `(meshIndex, materialIndex)`.
2. Stabile Sortierung.
3. Gruppengrößen und Offsets berechnen.

**Akzeptanz:** Gleiche Meshes/Materialien landen in einer Gruppe.  
**Abhängig von:** T06  
**Größe:** M

**Status:** umgesetzt. `BuildDrawGroups()` gruppiert stabil nach Mesh und
Material, `ExtractSystem::groupIndexFor()` vergibt stabile Gruppennummern, und
der Renderer faellt Gruppen zusaetzlich nach Inhaltart.

### T09 – Per-Mesh instanced Draw
**Ziel:** Statische Geometrie mit dynamischen Instanzen zeichnen.

**Schritte:**
1. GpuMesh binden.
2. InstanceBuffer binden.
3. `glDrawElementsInstanced` pro Gruppe.

**Akzeptanz:** Statisches Mesh bleibt im VRAM; nur Instanzdaten ändern sich.  
**Abhängig von:** T04, T07, T08  
**Größe:** M

**Status:** umgesetzt. Der Frame zeichnet ueber indirekte Kommandos mit `firstIndex`/`baseVertex` pro Mesh- und Materialgruppe; die Mesh-Ranges bleiben ueber Frames stabil. Engine-`DrawGroup`-Grenzen und Renderer-Gruppen sind gegeneinander getestet.

### T10 – Renderer-Frame-API
**Ziel:** Einheitlicher Frame-Ablauf.

**Schritte:**
1. `beginFrame`, `end3d`, `begin2d`, `end2d`, `present`.
2. Klare Zuständigkeit für Clear/Viewport.
3. Dokumentieren, was pro Frame passiert.

**Akzeptanz:** Minimales Programm rendert mit der neuen API einen Frame.  
**Abhängig von:** T03  
**Größe:** S

**Status:** umgesetzt. `BeginFrame3d`/`SubmitBatch3d`/`EndFrame3d`, der
`engine::FrameGraph` mit `beginFrame`/`endFrame` und die 2D-Pfade bilden den
Frame-Ablauf; Clear und Viewport liegen in der Verantwortung des Renderers.

---

## Meilenstein 2: ECS-Extraktion und Systeme

### T11 – ECS-Komponenten
**Ziel:** Instanzen und Assets im ECS abbilden.

**Schritte:**
1. `Transform`, `MeshRef`, `RenderInstance`.
2. Tags `StaticRender`, `DynamicRender`, `RenderDirty`.
3. Registrierung/Meta für Debug/Serialisierung.

**Akzeptanz:** Entities können statisch/dynamisch markiert werden.  
**Abhängig von:** T02  
**Größe:** S

**Status:** umgesetzt. `scene::Transform`, `engine::MeshRenderer`,
`engine::PrimitiveRenderer`, `engine::ShapeRenderer`, `engine::Text3d` und
`engine::RenderInstance` sind ECS-Komponenten ohne GL-Handles; `StaticRender`,
`DynamicRender` und `RenderDirty` sind Marker dafuer.

### T12 – InputSystem
**Ziel:** Rohinput aus dem einzigen Hauptfenster in einen zentralen `InputState` schreiben.

**Schritte:**
1. `InputState`-Singleton.
2. System in `PreUpdate`.
3. `GetMainWindow()` als einzige Input-Quelle nutzen.
4. Tastatur, Maus und Gamepad in `InputState` abbilden.
5. `quit`-Flag.

**Akzeptanz:** Gameplay-Systeme lesen nur `InputState`; kein direkter Fenster-/Input-Zugriff außerhalb des InputSystems.  
**Abhängig von:** T11  
**Größe:** S

**Status:** umgesetzt. `sgl::engine::InputSystem` und `sgl::engine::InputState` sind implementiert; `RegisterInputSystem()` registriert ein flecs-System in `flecs::PreUpdate`.

### T12b – Single-Window-Integration und Input-Fassade
**Ziel:** Fenster, Renderer und Input endgültig auf genau eine Quelle zusammenführen.

**Schritte:**
1. `CreateMainWindow` und `GetMainWindow` als einzigen Fensterzugang etablieren.
2. Input-Fassade für Tastatur, Maus und Gamepad am Fenster.
3. Renderer/ECS nutzen ausschließlich dieses Handle.
4. Sicherstellen, dass keine ECS-Komponente einen Fensterzeiger hält.
5. Lebensdauer Fenster → RenderDevice → ECS-World dokumentieren.

**Akzeptanz:** Es gibt genau ein Fenster, eine Input-Quelle und ein RenderDevice; kein Multi-Window-Code.  
**Abhängig von:** T03, T12  
**Größe:** M

**Status:** umgesetzt. `CreateMainWindow()`, `GetMainWindow()`, `HasMainWindow()` und `DestroyMainWindow()` sind als Single-Window-Fassade vorhanden. `engine::InputSystem` liest das Hauptfenster bzw. explizit übergebenes Fenster und schreibt den ECS-Singleton `engine::InputState`. Die neuen ECS-Beispiele nutzen ausschließlich diese Fassade.

### T13 – Camera- und PlayerMovement-Systeme
**Ziel:** Input in Kamera-/Spielerbewegung übersetzen.

**Schritte:**
1. `CameraController` und `PlayerController`.
2. Kamera-Yaw/Pitch aus `InputState.look`.
3. Bewegung relativ zur Kamera.
4. `DeltaTime` berücksichtigen.

**Akzeptanz:** WASD/Pfeiltasten bewegen Spieler/Kamera deterministisch.  
**Abhängig von:** T12  
**Größe:** M

**Status:** in den neuen ECS-Beispielen umgesetzt. Die Beispiele enthalten lokale `CameraController`/`PlayerController` und lesen nur `engine::InputState`.

### T14 – Dirty Tracking
**Ziel:** Nur geänderte Instanzen aktualisieren.

**Schritte:**
1. `OnSet`-Observer für `Transform`/`MeshRef`.
2. `RenderDirty` setzen.
3. Optional `query.changed()`/`modified()` nutzen.

**Akzeptanz:** Unveränderte statische Instanzen werden nicht neu geschrieben.  
**Abhängig von:** T11  
**Größe:** M

**Status:** umgesetzt. `OnSet`-Observer und der Marker `engine::RenderDirty`:
nur geaenderte statische Instanzen werden neu extrahiert, und `RenderSystem`
entfernt den Marker nach der Extraktion.

### T15 – ExtractSystem
**Ziel:** ECS-Entities in Instanzdaten übersetzen.

**Schritte:**
1. Query `Transform + MeshRef + RenderInstance`.
2. Statische und dynamische Pfade trennen.
3. Nur Dirty/dynamische Entities schreiben.
4. Kompakte Draw-Gruppen erzeugen.

**Akzeptanz:** Extraktion erzeugt korrekte Instanzdaten für statisch/dynamisch.  
**Abhängig von:** T08, T14  
**Größe:** M

**Status:** umgesetzt. `engine::ExtractSystem` trennt statische und dynamische
Records, schreibt nur Dirty-/dynamische Entities neu und erzeugt kompakte
Draw-Gruppen mit stabilen Gruppennummern (`staticRevision()`, `groupCount()`).

### T16 – Slot-Allokation und Free-List
**Ziel:** Instanz-Slots bei Add/Remove verwalten.

**Schritte:**
1. `OnAdd`/`OnRemove`-Observer.
2. Free-List für Slots.
3. Swap-Remove für dynamische Instanzen.

**Akzeptanz:** Entities können zur Laufzeit erzeugt/zerstört werden, ohne Slots zu leaken.  
**Abhängig von:** T11  
**Größe:** M

**Status:** umgesetzt. `RenderSlotAllocator` mit Free-List und Slot-Reuse;
Observer geben Slots bei Entity-Zerstoerung frei und stellen sie wieder bereit
(`tests/test_render_instance.cpp`, `tests/test_extract_system.cpp`).

### T17 – RenderSystem 3D
**Ziel:** Statische und dynamische Meshes sowie HUD zeichnen.

**Schritte:**
1. Queries für `StaticRender`/`DynamicRender` cachen.
2. Kamera aus ECS holen.
3. Statische/dynamische Draws ausführen.
4. HUD-Pass anhängen.

**Akzeptanz:** 3D-Szene mit statischem Level und dynamischen Objekten rendert.  
**Abhängig von:** T09, T15  
**Größe:** M

**Status:** umgesetzt. `engine::RenderSystem` fuellt den persistenten statischen
Batch, den dynamischen Batch und den 3D-Text, uebergibt alles an `Render3d` und
haengt den 2D-/HUD-Pass an; Kamera und Lichter kommen aus der Szene.

---

## Meilenstein 3: 2D-Draw-API

### T18 – ShapeBatch2d
**Ziel:** Rechtecke, Kreise, Ellipsen, Polygone effizient sammeln.

**Schritte:**
1. CPU-Tessellation der Grundformen.
2. Vertex-/Index-RingBuffer.
3. Gruppierung nach Blend/Depth.

**Akzeptanz:** Alle 2D-Fills laufen über einen Batch.  
**Abhängig von:** T10  
**Größe:** M

**Status:** umgesetzt (als Batch-Pfad, nicht als eigene Klasse): alle 2D-Fills
laufen ueber `Render2dDevice` mit GPU-Geometrie pro Batch (LRU-Cache statt
Per-Frame-Ring); statische Formen kommen zusaetzlich aus `StaticBatch2d` und
`ShapeMeshes`.

### T19 – LineBatch2d (Basis)
**Ziel:** Linien und Polylinien als Quads zeichnen.

**Schritte:**
1. Linienexpansion.
2. Vertex-/Index-RingBuffer.
3. Grundlegende Breite und Farbe.

**Akzeptanz:** `DrawLine`/`DrawPolyline` funktionieren.  
**Abhängig von:** T10  
**Größe:** M

**Status:** umgesetzt. `DrawLine`/`DrawPolyline` laufen ueber denselben
Tessellator (`sgl::detail::TessellateStroke`); Breite und Farbe wirken pro
Kommando, duenne Linien bleiben `GL_LINES`.

### T20 – Line Joins, Caps, AA
**Ziel:** Hochwertige Linien.

**Schritte:**
1. Butt/Square/Round Caps.
2. Miter/Bevel/Round Joins.
3. Miter-Limit.
4. AA über MSAA oder Distanz-Shader.

**Akzeptanz:** Polygonecken und Linienenden sehen sauber aus.  
**Abhängig von:** T19  
**Größe:** M

**Status:** umgesetzt. Caps (Butt/Square/Round), Joins (Miter/Bevel/Round),
Miter-Limit und Strichmuster sind oeffentlich (`LineStyle`) und wirken in der
dynamischen 2D-API, in `StaticBatch2d` und in den statischen Form-Meshes;
Kantenglaettung kommt aus MSAA.

### T21 – TexturedBatch2d
**Ziel:** Texturen und Sprites effizient sammeln.

**Schritte:**
1. Textured Quads.
2. Gruppierung nach Textur/Bindless-Handle.
3. Tint/Flip/Origin.

**Akzeptanz:** `DrawTexture`/`DrawSprite` laufen über den Batch.  
**Abhängig von:** T10  
**Größe:** M

**Status:** umgesetzt. `DrawTexture`/`DrawSprite` laufen ueber den 2D-Batch mit
Tint, Flip und Origin; die Gruppierung folgt der Textur bzw. dem
Bindless-Handle.

### T22 – TextBatch2d
**Ziel:** Bitmap-/SDF-/MSDF-Text als Quads.

**Schritte:**
1. Font-Atlas persistent.
2. Quad-Erzeugung pro Glyphe.
3. Gruppierung nach Font-Art.
4. Pixel-Snapping optional.

**Akzeptanz:** `DrawText(Font)` funktioniert in allen drei Font-Arten.  
**Abhängig von:** T21  
**Größe:** M

**Status:** umgesetzt. `DrawText` laeuft ueber den 2D-Textpfad mit persistentem
Glyphenatlas; `Font` deckt Bitmap, SDF und MSDF ab (`FromSdf`, `FromMsdf`,
`LoadSdf`, `LoadMsdf`).

### T23 – Immediate2d-Kompatibilitätsschicht
**Ziel:** Bestehende Draw-Funktionen bleiben nutzbar.

**Schritte:**
1. `Immediate2d` mit Shape/Line/Textured/Text-Batches.
2. Bestehende API ruft diese Batches auf.
3. Kein persistenter Mesh-Zwang.

**Akzeptanz:** Alte 2D-Beispiele laufen ohne API-Bruch.  
**Abhängig von:** T18, T19, T21, T22  
**Größe:** S

**Status:** umgesetzt. Die bestehende 2D-API (`DrawRectangle`, `DrawLine`,
`DrawTexture`, `DrawText` und Co.) laeuft unveraendert durch den Batch-Pfad;
kein persistenter Mesh-Zwang, alle 2D-Beispiele laufen ohne API-Bruch.

### T24 – HUD-Pass
**Ziel:** HUD immer über der Szene zeichnen.

**Schritte:**
1. Eigener 2D-Pass nach 3D.
2. Klarer Depth-/Blend-State.
3. HUD-Text/Formen.

**Akzeptanz:** 2D- und 3D-Szenen können ein HUD rendern.  
**Abhängig von:** T23  
**Größe:** S

**Status:** umgesetzt. Der 2D-Pass zeichnet nach dem 3D-Pass mit eigenem
Depth-/Blend-State; die Beispiele haengen HUD-Text und -Formen als eigenen
2D-Abschnitt an, und die HUD-Zeilen zeigen die Renderer-Statistik.

### T25 – Statische 2D-Builder
**Ziel:** Formen einmal backen.

**Schritte:**
1. `BuildRectangleMesh`, `BuildCircleMesh`, `BuildPolygonMesh`.
2. Optional Rounded Rect/Ellipse.
3. Rückgabe als Mesh/Asset.

**Akzeptanz:** Statische Formen werden nur einmal hochgeladen.  
**Abhängig von:** T04  
**Größe:** M

**Status:** umgesetzt. `sgl/ShapeMeshes.hpp` liefert `BuildRectangleMesh`, `BuildCircleMesh`, `BuildEllipseMesh` und `BuildPolygonMesh` (mit Löchern) als `sgl::Mesh` in der Ebene `z = 0`. Solche Meshes werden über den Geometrie-Pool nur einmal hochgeladen und über Instanzen vervielfältigt. `ShapeDescription` und `BuildShapeMesh3d()` beschreiben eine Form rein auf der CPU, `ShapeMeshCache3d` haelt identische Beschreibungen als identisches Mesh, und die ECS-Komponente `engine::ShapeRenderer` instanziiert sie ohne Mesh- oder GL-Referenz in der Komponente.

### T26 – Spline-Flattening und Baking
**Ziel:** Bezier/Catmull-Rom korrekt in Linien umsetzen.

**Schritte:**
1. Flattening mit fester/adaptiver Segmentzahl.
2. Dynamisch: in LineBatch.
3. Statisch: `BuildSplineMesh`.

**Akzeptanz:** `DrawBezierSpline`/`DrawCatmullRomSpline` funktionieren dynamisch und gebacken.  
**Abhängig von:** T19  
**Größe:** M

**Status:** umgesetzt. Der dynamische Pfad (`DrawBezierSpline`, `DrawCatmullRomSpline`) flattet mit Segmentzahl 2..256; `BuildSplineMesh` backt dieselbe Kurve als Maschenstreifen mit Dicke und Bogenlaengen-UVs.

---

## Meilenstein 4: 3D-Primitive und Meshes

### T27 – PrimitiveCache3d
**Ziel:** Cube/Sphere/Cone/... einmal erzeugen.

**Schritte:**
1. Cache-Key inkl. Segmente/Ringe.
2. GpuMesh erzeugen.
3. Wiederverwendung.

**Akzeptanz:** `DrawCube` & Co. erzeugen keine neuen Vertexdaten pro Frame.  
**Abhängig von:** T04  
**Größe:** M

**Status:** umgesetzt. `PrimitiveCache3d` schluesselt nach Primitivart und
Segmentzahl, `GetPrimitiveMesh3d()` liefert das gecachte Mesh oeffentlich, und
`engine::PrimitiveRenderer` instanziiert es ohne neue Vertexdaten pro Frame.

### T28 – PrimitiveBatch3d
**Ziel:** Primitive als Instanzen zeichnen.

**Schritte:**
1. `DrawCube(transform, color)` → Instanz.
2. Material-Override.
3. Gruppierung nach Primitive/Material.

**Akzeptanz:** Viele Primitive mit wenigen Draw-Calls.  
**Abhängig von:** T09, T27  
**Größe:** M

**Status:** umgesetzt (ohne eigene Klasse): Primitive laufen als Instanzen durch
`Batch3d` und die Draw-Gruppen; gleiche Primitivart und Material verschmelzen
zu einer Gruppe mit einem Draw-Call, eine eigene `PrimitiveBatch3d` ist nicht
noetig.

### T29 – MeshBatch3d
**Ziel:** Allgemeine Meshes instanziert zeichnen.

**Schritte:**
1. `DrawMesh(mesh, transform[, material])` → Instanz.
2. GpuMesh-Cache nutzen.
3. Statisch/dynamisch unterscheiden.

**Akzeptanz:** Statische Meshes bleiben persistent.  
**Abhängig von:** T09  
**Größe:** S

**Status:** umgesetzt. `Batch3d::addInstance`, `engine::MeshRenderer` und der
Geometrie-Pool zeichnen allgemeine Meshes instanziert: statisch persistent,
dynamisch pro Frame.

### T30 – Font3d-Text-Mesh-Cache
**Ziel:** Text-Meshes nicht jeden Frame neu bauen.

**Schritte:**
1. Cache-Key `(Font, Text, Size, Depth, Quality)`.
2. Reuse bei gleichem Text.
3. Optional LRU/Limit.

**Akzeptanz:** Statischer 3D-Text löst keinen Rebuild pro Frame aus.  
**Abhängig von:** T29  
**Größe:** M

**Status:** umgesetzt. `TextMeshCache3d` schluesselt nach Font, Text, Groesse,
Tiefe und Qualitaet; statischer 3D-Text (`StaticRender`) laeuft ueber den
persistenten Batch und loest ohne Aenderung keinen Rebuild aus.

---

## Meilenstein 5: Optionale Ausbaustufen

### T32 – Persistenter kombinierter Pool + MultiDrawIndirect
**Ziel:** Draw-Calls bei vielen Meshes reduzieren.

**Schritte:**
1. Arena-/Free-List-Allocator.
2. Statische Meshes einmal anhängen.
3. Indirect-Commands.
4. Nur bei Bedarf aktivieren.

**Akzeptanz:** Viele Meshes/Instanzen mit wenigen Draw-Calls, ohne statische Re-Uploads.  
**Abhängig von:** T09, T15  
**Größe:** L

**Status:** umgesetzt. Der Geometrie-Pool haengt Meshes in freien Bereich an
(Free-List-artige Ranges, Compaction), der Bindless-Pfad zeichnet den Frame in
einem `glMultiDrawElementsIndirect`-Aufruf fuer Dreiecke und einem zweiten fuer
Linien, ohne statische Re-Uploads.

### T33 – GPU-Culling
**Ziel:** CPU bei großen Szenen entlasten.

**Schritte:**
1. Instanzen in SSBO.
2. Compute-Frustum-Culling.
3. Indirect Count/Commands.

**Akzeptanz:** Sichtbarkeits-Culling läuft auf der GPU.  
**Abhängig von:** T32  
**Größe:** L

**Status:** umgesetzt. Compute-Culling ueber Instanz-SSBOs (`glDispatchCompute`
fuer Instanzen und Kommandos), aktivierbar ueber `Render3dSettings::gpuCulling`
mit Schwelle `gpuCullingThreshold`; `stats.gpuCulling` zeigt den gewaehlten Pfad.

---

## Meilenstein 6: Qualität und Dokumentation

### T34 – Tests: persistente Meshes
**Ziel:** Sicherstellen, dass statische Geometrie nicht neu hochgeladen wird.

**Schritte:**
1. Zähler für Mesh-Uploads.
2. Zwei Frames mit gleicher Szene.
3. Assert: Upload-Zähler bleibt konstant.

**Akzeptanz:** Test schlägt fehl, wenn pro Frame neu hochgeladen wird.  
**Abhängig von:** T05, T09  
**Größe:** S

**Status:** umgesetzt. `tests/test_render_cache.cpp` zaehlt Uploads: gleiche
Szene laedt nach Frame 1 nichts nach, Karenzzeit, Obergrenzen, Churn und
Compaction sind getestet; Model- und Font-Assets laufen persistent
(`tests/test_draw_assets.cpp`).

### T35 – Tests: dynamische Instanzen
**Ziel:** Sicherstellen, dass nur Instanzdaten aktualisiert werden.

**Schritte:**
1. Transform ändern.
2. Mesh-Upload-Zähler prüfen.
3. InstanceBuffer-Upload prüfen.

**Akzeptanz:** Mesh bleibt unverändert, Instanzdaten ändern sich.  
**Abhängig von:** T07, T15  
**Größe:** S

**Status:** umgesetzt. Transform-Aenderung erhoht nur Instanz-Uploads
(`[render3d][cache][slotupload]`, `[engine][rendersystem][instancecache]`), die
Mesh-Upload-Zaehler bleiben stehen.

### T36 – Tests: Draw-API
**Ziel:** Alle 2D-/3D-Zeichenfunktionen abdecken.

**Schritte:**
1. Headless-Tests für Shapes/Lines/Text/Sprites.
2. Smoke-Tests für 3D-Primitive/Meshes.
3. Kein Crash bei leeren/ungültigen Daten.

**Akzeptanz:** Draw-API ist regressionstestbar.  
**Abhängig von:** T23, T28, T29  
**Größe:** M

**Status:** umgesetzt. `tests/test_draw_api.cpp` (`[drawapi][2d]`, `[drawapi][3d]`, `[drawapi][empty]`) spielt die 2D- und 3D-Zeichenfunktionen headless durch, einschliesslich entarteter und leerer Eingaben. Dabei wurden zwei Statistik-Luecken geschlossen: ein leerer 3D-Frame meldet jetzt eigene null-Werte statt der des vorherigen Frames, und der 2D-GPU-Timer gehoert pro Kontext zum `Render2dDevice` statt einem `thread_local` Objekt.

### T37 – Debug-Overlay und Metriken
**Ziel:** Draw-Calls, Uploads, Instanzen sichtbar machen.

**Schritte:**
1. Zähler: Draw-Calls, Mesh-Uploads, Instance-Uploads.
2. Overlay im HUD.
3. Optional GPU-Timer.

**Akzeptanz:** Performance-Engpässe sind sichtbar.  
**Abhängig von:** T24  
**Größe:** M

**Status:** umgesetzt. `FormatRender3dStats()`/`FormatRender2dStats()` zeigen
Draw-Calls, Instanzen, Pool-Laengen, Upload- und Compaction-Zaehler sowie
GPU-Zeit (`gpuTimeMs`); die HUD-Zeilen der Beispiele nutzen sie.

### T38 – Beispiele und Dokumentation
**Ziel:** Die Architektur praktisch zeigen.

**Schritte:**
1. 2D-Game-Beispiel mit HUD auf Basis von flecs.
2. 3D-Game-Beispiel mit HUD und Instancing auf Basis von flecs.
3. Beispiele nutzen ausschließlich das globale Hauptfenster.
4. InputSystem, CameraSystem, PlayerMovementSystem, RenderSystem zeigen.
5. Dokumentation der Systeme/Phasen.
6. README-Abschnitt zu statisch/dynamisch.

**Akzeptanz:** Beispiele bauen und laufen; Dokumentation beschreibt die Pfade; nur ein Fenster.  
**Abhängig von:** T17, T23, T28  
**Größe:** M

**Status:** umgesetzt. `examples/2d/2d_ecs.cpp` und `examples/3d/3d_ecs.cpp` bauen und nutzen `CreateMainWindow()`, `RegisterInputSystem()`, `RegisterRenderSystem()` und `FrameGraph()`. Der README-Abschnitt "Single-Window- und ECS-Renderarchitektur" beschreibt die statischen und dynamischen Renderpfade, ExtractSystem/InstanceBuffer/DrawGroups, die GPU-Cache-Diagnose inklusive Stats-Felder, den 2D-Geometrie-Cache, Karenzzeit und Pool-Grenze, die Delta-Instanz-Uploads sowie Formen (`ShapeMeshes`, `ShapeRenderer`).

---

## Empfohlene Reihenfolge

1. T01–T03
2. T04–T10
3. T11–T17 (inkl. T12b)
4. T18–T26
5. T27–T30
6. T34–T38
7. Optional: T32–T33

## Nicht-Ziele für den ersten Durchlauf

- Kein GPU-driven Renderer.
- **Kein Multi-Window/Shared-Context-Support – genau ein Fenster.**
- Keine Mesh-Shader.
- Kein vollständiges Material-/Shader-System.
- Keine automatische Defragmentierung des Geometrie-Pools.

## Definition of Done pro Meilenstein

- Alle Aufgaben des Meilensteins erledigt.
- Tests grün.
- Keine statischen Mesh-Re-Uploads pro Frame.
- Keine GL-Objekte in ECS-Komponenten.
- Genau ein Fenster, ein Kontext, ein RenderDevice.
- Input ausschließlich über das `InputSystem`.
- HUD und 3D/2D-Szene rendern gemeinsam.
- Dokumentation/Beispiel aktualisiert.

---

## 23. Umsetzungsstatus (Stand 2026-12-04)

### Umgesetzt

- **Single-Window-Fassade:**
  - `CreateMainWindow(const WindowHints&)`
  - `CreateMainWindow(i32 width, i32 height, std::string_view title, i32 samples = 4)`
  - `GetMainWindow()`
  - `HasMainWindow()`
  - `DestroyMainWindow()`
  - Internes Hauptfenster-Registry in `sgl::detail` mit `SetMainWindow()` und `ClearMainWindowIf()`.
  - `Window::~Window()` und `TerminatePlatform()` bereinigen das globale Handle.
  - `Terminate()` zerstört das Hauptfenster vor der Plattform-Terminierung.

- **Zentrale Input-Fassade:**
  - `sgl::engine::InputState` als kleiner ECS-Singleton ohne Fenster-/GL-Handles.
  - `sgl::engine::InputSystem` mit Standardaktionen `move`, `look`, `fire`, `primary`, `quit`.
  - `InputSystem::update(Window*)`, `update(const Window&)`, `update(const sgl::InputState&)`.
  - ECS-Schreibvarianten `update(..., flecs::world&)`.
  - `RegisterInputSystem()` registriert ein flecs-System in `flecs::PreUpdate`.
  - `App` besitzt jetzt `engine::InputSystem`; `getInputMap()` bleibt für Kompatibilität erhalten.

- **ECS-Komponenten für Lebensdauer-Marker:**
  - `sgl::engine::StaticRender`
  - `sgl::engine::DynamicRender`
  - `sgl::engine::RenderDirty`
  - Diese Marker enthalten keine GL-Objekte und sind flecs-tauglich.

- **Beispiele:**
  - `examples/2d/2d_ecs.cpp`: 2D-Szene mit `CreateMainWindow()`, `InputSystem`, `RenderSystem`, `FrameGraph`, HUD und Spielerbewegung.
  - `examples/3d/3d_ecs.cpp`: 3D-Szene mit statischem Boden, Spieler, vielen Cube-Instanzen, Kamera-/Spieler-Systemen und HUD.
  - `examples/2d/2d_scratch.cpp` nutzt jetzt `CreateMainWindow()`/`DestroyMainWindow()`.

- **Tests:**
  - `tests/test_input_system.cpp`: Rohinput → `engine::InputState`, quit-Kante, ECS-Singleton.
  - `tests/test_main_window.cpp`: Hauptfenster wird nur einmal erzeugt, global gefunden und sauber zerstört.
  - `tests/test_meshfont.cpp`: Datei-Handle wird vor `remove_all()` geschlossen; Windows-Test läuft stabil.
- `README.md`: neuer Abschnitt zur Single-Window-/ECS-Renderarchitektur und zu den neuen ECS-Beispielen.

### Umgesetzt in der zweiten Runde

- **T02 AssetHandles/Registry:**
  - `AssetId`, `AssetHandle<T>`, `AssetRegistry` mit Generation und Free-List.
  - `tests/test_asset_registry.cpp`.

- **T06/T08/T16 Instanz- und Slot-Infrastruktur:**
  - `RenderInstance`, `RenderInstanceRecord`, `DrawGroup`, `InstanceBuffer`,
    `RenderSlotAllocator`, `BuildDrawGroups`.
  - Slot-Free-List mit OnAdd/OnRemove-Observern im `ExtractSystem`.
  - `tests/test_render_instance.cpp` und `tests/test_extract_system.cpp`.

- **T14/T15 Dirty Tracking und ExtractSystem:**
  - `ExtractSystem` übersetzt `MeshRenderer`/`Transform` in Instanzrecords.
  - Statische Records werden nur bei `RenderDirty` oder Strukturänderung neu
    aufgebaut.
  - Dynamische Records werden pro Frame extrahiert.
  - Draw-Gruppen werden nach Mesh/Material gruppiert.

- **T17 RenderSystem 3D:**
  - `RenderSystem` nutzt intern `ExtractSystem`.
  - Statische und dynamische Mesh-Instanzen werden getrennt gezählt und in
    `Batch3d` übersetzt.
  - HUD/Text bleibt als separater 2D-Pass im FrameGraph.

- **T34/T35 persistente Meshes und dynamische Instanzen:**
  - `Render3dStats` enthält `geometryPoolRebuilds`, `geometryPoolCacheHits`,
    `materialUploads` und `instanceUploads`.
  - `tests/test_render_cache.cpp` prüft: gleiches Mesh -> kein zweiter
    Geometrie-Pool-Rebuild; Transform-Änderung -> mehr Instanz-Uploads.

- **T37 Debug-Overlay und Metriken:**
  - `FormatRender3dStats()` als kompakte HUD-Zeile.
  - `2d_ecs` und `3d_ecs` zeigen Render-Metriken im HUD.

### Umgesetzt in der dritten Runde

- **T04/T05 GPU-Cache intern expliziter:**
  - Interne `GpuMesh3d`-Struktur mit `bounds`, Datenzeigern, Counts und
    `revision`.
  - `GeometryPool3d::revision` steigt nur bei echtem Rebuild.
  - `Material::getId()` ist jetzt eine Aenderungsrevision; Setter invalidieren
    den Material-Cache.
  - `Render3dStats` zeigt `geometryPoolMeshes`, `geometryPoolRevision` und
    `materialCacheSize`.
  - `tests/test_render_cache.cpp` prueft Material-Aenderung ohne
    Geometrie-Pool-Rebuild.
  - Oeffentliche Diagnose: `GetRender3dMeshCacheInfo()` und
    `GetRender3dMaterialCacheInfo()` liefern Mesh-Revision, `baseVertex`,
    `bounds`, `materialId` und Map-Anzahl ohne GL-Handles.
  - `tests/test_render_cache.cpp` (`[render3d][cache][info]`).

- **T07/T09 persistente Instanzpfade:**
  - `Batch3d::addInstance(mesh, transform, material)` fuellt einen Batch direkt,
    ohne Sammel-Modus.
  - `ExtractSystem::staticRevision()` steigt nur bei echtem statischen Rebuild.
  - `RenderSystem` haelt einen persistenten `staticBatch3d()` fuer die statische
    Szene und baut ihn nur bei Revisions- oder Kameraenderung neu um.
  - Statische Instanzen werden nicht mehr pro Frame sortiert und neu abgelegt;
    dynamische Instanzen bleiben im Per-Frame-Pfad.
  - `staticBatchRebuilds()` macht das Verhalten messbar.
  - `Batch3d` traegt `getId()`/`getRevision()`; `Render3d` cacht das CPU-Layout
    unveraenderter Batches (`BatchLayout3d`) und sammelt Instanzen nur bei
    Aenderung neu.
  - `Render3dStats::batchLayoutRebuilds` und `batchLayoutCacheHits` zeigen das
    Verhalten, `FormatRender3dStats()` als `layout=`/`layoutHit=`.
  - `tests/test_render_system_static.cpp` (`[engine][rendersystem][staticbatch3d]`).
  - `tests/test_render_cache.cpp` (`[render3d][cache][staticbatch]`,
    `[render3d][cache][batchlayout]`).

- **T18–T26 statischer 2D-Bau:**
  - `sgl::StaticBatch2d` sammelt Rechtecke, Kreise, Ellipsen, Dreiecke, Polygone,
    Linien und Polylinien als wiederverwendbaren `Batch2d`.
  - `AppendBatch2d()` fuellt einen bestehenden `Batch2d` weiter, ohne ihn zu
    loeschen.
  - `RenderSystem` nutzt `AppendBatch2d()` fuer Text nach Sprites.
  - `RenderSystem` besitzt einen eigenen `StaticBatch2d`
    (`renderSystem.staticBatch2d()`), baut ihn pro Frame und reicht ihn vor den
    dynamischen 2D-Kommandos ein.
  - `2d_ecs` nutzt einen statischen 2D-Hintergrund.
  - `tests/test_static_batch2d.cpp`.
  - `tests/test_render_system_static2d.cpp`.

- **T27–T30 Font3d-Text-Mesh-Cache:**
  - `sgl::TextMeshCache3d` cacht `BuildTextMesh`-Meshes nach Font, Text, Size,
    Depth und Quality.
  - `getShared()` liefert `shared_ptr<Mesh>` fuer `MeshRenderer`.
  - Neue ECS-Komponente `engine::Text3d` nutzt den internen Cache direkt im
    `RenderSystem`.
  - `3d_ecs` nutzt `Text3d` fuer gecachten statischen 3D-Text.
  - `tests/test_text_mesh_cache.cpp`.
  - `tests/test_render_system_text3d.cpp`.
  - `tests/test_primitive_cache.cpp` prueft den bestehenden PrimitiveCache3d.

- **Backend-Korrektur:**
  - Der Win32-Backend entfernt die Fensterklasse bei `Terminate()` und
    behandelt `ERROR_CLASS_ALREADY_EXISTS` beim erneuten Initialisieren.
  - Mehrere `CreateMainWindow()`/`DestroyMainWindow()`-Zyklen laufen damit im
    selben Prozess; OpenGL-Tests in einem Testlauf werden nicht mehr
    uebersprungen.

- **T27–T30 Primitive-Cache nach außen gekehrt:**
  - `sgl::PrimitiveKind3d` und `sgl::GetPrimitiveMesh3d(kind, arg0..arg3)` liefern
    die stabilen Einheitsprimitive als CPU-`Mesh` ohne GL-Handles.
  - Neue ECS-Komponente `engine::PrimitiveRenderer` ohne eigenes Mesh-Asset.
  - `ExtractSystem` behandelt `PrimitiveRenderer` wie `MeshRenderer`
    (Slots, Dirty-Observer, statische/dynamische Records).
  - `3d_ecs` nutzt `PrimitiveRenderer` fuer Boden und 120 Blocks.
  - `tests/test_primitive_renderer.cpp`.

### Umgesetzt in der vierten Runde

- **T07/T09 Frame-Layout-Cache:**
  - `Render3d` cacht das komplette Frame-Layout (`FrameLayout3d`): Sortierung,
    Draw-Gruppen, indirekte Kommandos, Bounds und Instanzmatrizen.
  - Der Schluessel kombiniert Batch-Id/-Revision/-Anzahl, Mesh-Daten,
    Material-`getId()` und Bindless-Zustand; zusaetzlich muss die
    Geometrie-Pool-Revision unveraendert sein.
  - Unveraenderte Szenen werden nicht mehr pro Frame sortiert, gruppiert oder
    neu gebunden; Culling und Kamera bleiben pro Frame aktiv.
  - `Render3dStats::frameLayoutRebuilds`/`frameLayoutCacheHits`,
    `FormatRender3dStats()` als `frame=`/`frameHit=`.
  - `tests/test_render_cache.cpp` (`[render3d][cache][framelayout]`).

- **T34/T35 inkrementeller Geometrie-Pool:**
  - `GeometryPool3d` fuehrt CPU-Spiegel (`vertices`/`indices`) und Kapazitaeten.
  - Neue Meshes werden in freien Pufferbereich angehaengt, Meshes mit gleichen
    Abmessungen nur in ihrer eigenen Range neu geladen, Meshes mit anderen
    Abmessungen umgelegt.
  - Meshes des vorherigen Frames, die nicht mehr eingereicht werden, fallen aus
    der Map (kein Dereferenzieren abgelaufener Zeiger); ihr Bereich bleibt frei.
  - Kompakter Neuaufbau nur bei deutlicher Fragmentierung; Kapazitaet waechst
    geometric.
  - `baseVertex`/`firstIndex` eines lebenden Meshes bleiben stabil.
  - `Render3dStats::geometryPoolAppends`/`geometryPoolUpdates`
    (`append=`/`update=`).
  - `tests/test_render_cache.cpp` (`[render3d][cache][poolgrowth]`).

- **T04/T05 AssetIds bis in den GPU-Cache:**
  - `Batch3d::Instance` traegt optionale `meshId`/`materialId`;
    `Batch3d::addInstance(..., AssetId, AssetId)` gibt sie weiter.
  - `RenderSystem` fuellt den dynamischen 3D-Batch direkt ueber `addInstance()`
    und reicht die IDs des `ExtractSystem` in statischem und dynamischem Batch.
  - `GpuMesh3d::assetId` und `GpuMaterial3d::assetId` speichern die IDs;
    `MeshCacheInfo3d::assetId` und `MaterialCacheInfo3d::assetId` zeigen sie.
  - Der Frame-Layout-Schluessel enthaelt die Mesh-AssetIds.
  - `tests/test_render_cache.cpp` (`[render3d][cache][assetids]`).

- **T07/T09 Draw-Gruppen bis zur GPU-Range verfolgt:**
  - `Render3dStats::batches` zaehlt die Mesh-/Material-Gruppen des Renderers;
    `ExtractSystem::groupCount()` zaehlt die Engine-Gruppen.
  - `MeshCacheInfo3d::vertexCount` ergaenzt, damit `baseVertex`-Ranges
    ueberschneidungsfrei geprueft werden koennen.
  - Test vergleicht beide Zahlen, prueft getrennte Mesh-Ranges und dass
    AssetIds der Engine in den Pool-Eintraegen ankommen.
  - `tests/test_render_cache.cpp` (`[engine][rendersystem][drawgroups]`).

- **T04/T05 AssetId-Index in den GPU-Caches:**
  - `GeometryPool3d::byAsset` (AssetId -> Mesh) und
    `Render3dDevice::materialAssets` (AssetId -> Material) suchen Cache-Eintraege
    ueber die stabile ID, nicht nur ueber den Objektzeiger.
  - Zieht ein Mesh-Objekt um, bleibt sein Pool-Eintrag inkl. `baseVertex`,
    `firstIndex` und Eintrags-Revision erhalten; nur geaenderte Daten werden in
    der bestehenden Range neu geladen.
  - GPU-Materialien liegen auf dem Heap (`unique_ptr<GpuMaterial3d>`), darum
    bleibt ihre Adresse bei einem Rebind stabil; Revisionsaenderungen fuellen das
    bestehende Objekt.
  - `Render3dStats::geometryPoolRebinds` und `materialRebinds`
    (`rebind=`, `matRebind=`).
  - `tests/test_render_cache.cpp` (`[render3d][cache][assetrebind]`).

- **T18–T26 2D-Baukaesten erweitert:**
  - `StaticBatch2d::addTile`, `addTilemap` (Kachelplan, row-major, leere Quellen
    werden uebersprungen) und `addRaster` (CPU-Pixel mit Laufzusammenfassung pro
    Zeile, transparente Pixel entfallen).
  - `tests/test_static_batch2d.cpp` (`[render2d][staticbatch][tilemap]`,
    `[render2d][staticbatch][raster]`).

- **T07/T09 persistente Instanzdaten:**
  - Instanzmatrizen und Instanz-Kommandos liegen zusaetzlich zu den Per-Frame-
    Ring-Slots in persistenten SSBOs (`persistentInstanceMatrices`,
    `persistentInstanceCommands`).
  - Bedingung fuer die Wiederverwendung: Frame-Layout-Schluessel gleich,
    Geometrie-Pool-Revision gleich, Kapazitaet ausreichend. Dann entfaellt der
    Upload vollstaendig (`Render3dStats::instanceUploadSkips`, `uploadSkip=`).
  - Culling- und Vertex-Shader lesen beide Buffer `readonly`, deshalb ist das
    Teilen unveraendert sicher.
  - `tests/test_render_cache.cpp` (`[render3d][cache][instancebuffer]`,
    `[engine][rendersystem][instancecache]`).

### Umgesetzt in der fünften Runde

- **T18–T26 GPU-Geometrie pro 2D-Batch:**
  - `Render2dDevice` haelt pro `Batch2d` eigene GPU-Puffer (`GeometryCache` mit
    VAO/VBO/EBO, Kapazitaeten, Inhalts-Hash und `lastUse`); der Per-Frame-Ring
    wird für 2D-Geometrie nicht mehr benutzt.
  - Der Schluessel ist ein Inhalts-Hash (`Batch2dAccess::ContentHash`), der alle
    Vertex-Felder einzeln mischt; identischer Inhalt trifft den Cache, auch nach
    einem Neuaufbau des Batches.
  - `Batch2d::getRevision()` zaehlt Aenderungen als Diagnose.
  - `Render2dStats::geometryUploads`/`geometryCacheHits` und
    `FormatRender2dStats()` (`2d draw= ... upload= ... cache= ...`).
  - `tests/test_render_cache.cpp` (`[render2d][cache]`).

- **T04/T05 Karenzzeit und Eviction im Geometrie-Pool:**
  - `GpuMesh3d::lastUse` und `GeometryPool3d::frame` verfolgen, wann ein Eintrag
    zuletzt eingereicht wurde.
  - `Render3dSettings::meshGraceFrames` (Standard 120, `0` = sofort) bestimmt,
    wie lange eine Mesh-Range ohne Verwendung bleiben darf.
  - `PrunePool()` laeuft vor allen Pool-Entscheidungen und zusaetzlich im
    Frame-Layout-Trefferpfad; der AssetId-Index (`byAsset`) wird mit aufgeraeumt.
  - Waehrend der Karenzzeit gilt die Range als lebend, `baseVertex`/`firstIndex`
    bleiben also erhalten; erst danach wird sie freigegeben.
  - `Render3dStats::geometryPoolEvictions` (`evict=`),
    `MeshCacheInfo3d::lastUse`.
  - `tests/test_render_cache.cpp` (`[render3d][cache][eviction]`,
    `[render3d][cache][poolgrowth]` mit `meshGraceFrames = 0`).

- **T25/T26 statische 2D-Formen als 3D-Mesh:**
  - Neuer Header `sgl/ShapeMeshes.hpp`: `BuildRectangleMesh`, `BuildCircleMesh`,
    `BuildEllipseMesh`, `BuildPolygonMesh` (mit Löchern), `BuildSplineMesh`
    (Bézier oder Catmull-Rom als Maschenstreifen mit Dicke).
  - Ergebnisse sind normale `sgl::Mesh` in der Ebene `z = 0` (Normal +Z,
    Tangente +X, UVs 0..1) und koennen als Asset registriert und instanziiert
    werden.
  - `tests/test_shape_meshes.cpp` (`[shapes][meshbuilder]`,
    `[shapes][meshbuilder][polygon]`, `[shapes][meshbuilder][spline]`).

- **T07/T09 feingranulare Instanz-Uploads (Delta auf persistenten SSBOs):**
  - `Batch3d::setInstanceTransform(index, matrix)` aendert eine Instanz des
    persistenten statischen Batches; gleiche Matrix liefert `false` und hebt die
    Revision nicht.
  - `UploadInstanceDelta()` vergleicht den Instanzblock des Frames mit den
    CPU-Spiegeln `persistentMatrixData`/`persistentCommandData` und laedt die
    geaenderten Matrizen in zusammenhaengenden Laeufen nach (pro Lauf ein
    `glNamedBufferSubData`). Kommandos nur bei Unterschied.
  - Der Delta-Pfad braucht kein Shader-Umbauen: die Instanzen bleiben in einem
    gemeinsamen Frame-Block (SSBO 1), nur die geaenderten Bereiche werden
    geschrieben.
  - `ExtractSystem::rebuildStatic()` sortiert statische Records nach `record.slot`,
    damit die Reihenfolge unabhaengig von der Archetyp-Reihenfolge ist und ein
    dirty-Markieren nicht die gesamte Instanzordnung verschiebt.
  - `Render3dStats::instanceSlotUploads` (`slotUpload=`).
  - `tests/test_render_cache.cpp` (`[render3d][cache][slotupload]`).

- **T04/T05 harte Obergrenzen fuer den Geometrie-Pool:**
  - `Render3dSettings::maxPoolMeshes` (Standard `0` = unbegrenzt) begrenzt die
    Anzahl der Mesh-Ranges, `Render3dSettings::maxPoolBytes` die GPU-Bytes.
  - `PrunePool()` verdraengt nach der Karenzzeit: Kandidaten sind Eintraege, die
    dieser Frame weder als Meshzeiger noch ueber ihre AssetId braucht, sortiert
    nach `lastUse` (am laengsten ungenutzte zuerst).
  - `ClampPoolGrowth()` begrenzt die Kapazitaetsverdopplung, `RebuildPool()` fuehrt
    eine zu grosse Kapazitaet auf die Grenze zurueck, und `EnsureMeshes()` baut
    kompakt neu, wenn toter Raum die Bytegrenze ueberschreitet.
  - Eintraege des aktuellen Frames bleiben erhalten; braucht ein Frame mehr,
    ueberschreiten die Grenzen den Pool voruebergehend.
  - `Render3dStats::geometryPoolBytes` (`poolBytes=`).
  - `tests/test_render_cache.cpp` (`[render3d][cache][poolcap]`,
    `[render3d][cache][poolbytes]`).

- **T25/T26 ECS-Pfad fuer Formen (`ShapeRenderer`):**
  - `ShapeKind3d` und `ShapeDescription` (reine CPU-Daten mit `operator==`) plus
    `BuildShapeMesh3d(const ShapeDescription&)` in `sgl/ShapeMeshes.hpp`.
  - `sgl::ShapeMeshCache3d` haelt identische Beschreibungen als identisches
    `shared_ptr<Mesh>`, CPU-seitig und ohne GL-Handles.
  - `sgl::engine::ShapeRenderer` mit den Fabriken `rectangle`, `circle`,
    `ellipse`, `polygon`, `spline`; Material optional.
  - `ExtractSystem`: `makeShapeRecord()`, Observer fuer Komponente und Transform,
    Slot-Verwaltung, statischer und dynamischer Pfad, Diagnose
    `shapeMeshCacheSize()` und `staticEntityCount()`.
  - `tests/test_shape_renderer.cpp` (`[engine][extract][shapes]`,
    `[engine][rendersystem][shapes]`).
  - `examples/3d/3d_ecs.cpp` zeichnet jetzt statische Formen: zwei Kreise mit
    identischer Beschreibung (ein Mesh, eine Pool-Range) und ein Catmull-Rom-
    Streifen, alle flach auf dem Boden.

- **T08/T09 Draw-Gruppen auf GPU-Bereiche abgebildet und messbar gemacht:**
  - `sgl::DrawRangeInfo3d` und `sgl::GetRender3dDrawRanges()` liefern pro Gruppe
    die Index-Range (`firstIndex`/`indexCount`), die Vertex-Range (`baseVertex`)
    und den Instanzbereich (`instanceOffset`/`instanceCount`) des letzten Frames,
    dazu Mesh- und Material-AssetId.
  - `RecordDrawRanges()` fuellt sie im Neuaufbau und im Frame-Layout-Trefferpfad.
  - Getestet: Engine-Gruppen (Mesh/Material) entsprechen genau den GPU-Gruppen, die
    Instanzbereiche decken den Instanzblock lueckenlos ab, die Ranges stimmen mit
    `GetRender3dMeshCacheInfo()` ueberein, Gruppen desselben Meshes teilen ihre
    Geometrie-Range.
  - Erkenntnis: der Frame-Layout-Schluessel enthaelt Batch-Id, -Revision und
    Instanzanzahl. Ein pro Frame neu gebauter dynamischer Batch erzwingt daher
    einen Layout-Neuaufbau; Treffer liefern persistente Batches.
  - `tests/test_render_cache.cpp` (`[render3d][cache][drawranges]`,
    `[render3d][cache][drawranges][hit]`).

### Umgesetzt in der sechsten Runde

- **T07/T09 Gruppen-Hinweise der Engine bis in die Draw-Calls:**
  - `sgl::engine::ExtractSystem` fuehrt eine Gruppen-Registry pro
    Mesh/Material-Kombination (`DrawGroupKey`, `groupIndexFor()`,
    `groupHintCount()`, `pruneGroupIndices()`). Die Nummer ist stabil: eine neue
    Kombination bekommt eine neue Nummer am Ende, bestehende bleiben unangetastet,
    statische Hinweise verschieben also nicht, wenn eine dynamische Gruppe
    hinzukommt.
  - `RenderInstanceRecord::group` und `DrawGroup::group` tragen den Hinweis,
    `Batch3d::addInstance(..., u32 group)` und `sgl::kNoDrawGroup3d` geben ihn an
    den Renderer weiter (`sgl::engine::kNoDrawGroup` ist derselbe Sentinel, per
    `static_assert` gesichert).
  - `BuildFrameData()` folgt den Hinweisen: hint-belegte Instanzen werden nach
    Hinweis sortiert statt nach Objektadresse, Instanzen ohne Hinweis (direkte
    Batches, 3D-Text) folgen in kanonischer Zeigerreihenfolge, und eine
    Draw-Gruppe endet an jeder Gruppen- **und** Mesh-/Materialgrenze.
  - `CommandGroup::group` und `DrawRangeInfo3d::group` machen die Zuordnung
    sichtbar; `RenderSystem::collectText3d()` reicht denselben Hinweis weiter.
  - `tests/test_render_cache.cpp` (`[render3d][cache][grouphint]`,
    `[engine][rendersystem][grouphint]`).

- **T04/T05 Bytegrenze der persistenten Instanzpuffer:**
  - `Render3dSettings::maxInstanceBytes` (Standard `0` = unbegrenzt) begrenzt die
    GPU-Bytes der persistenten Instanz-SSBOs; die Grenze gilt fuer Matrizen und
    Kommandos zusammen (`ClampInstanceCapacity()`).
  - `EnsurePersistentInstanceBuffers()` wachst wie bisher verdoppelnd, gibt
    ueberschuessige Kapazitaet aber zurueck, sobald die Frame-Daten sie nicht mehr
    brauchen. Braucht ein Frame mehr, ueberschreiten die Puffer die Grenze
    voruebergehend.
  - `Render3dStats::instanceBytes` (`instBytes=`).
  - `tests/test_render_cache.cpp` (`[render3d][cache][instancebytes]`).

- **T36 Regressionstests der Zeichen-API:**
  - `tests/test_draw_api.cpp` (`[drawapi][2d]`, `[drawapi][3d]`,
    `[drawapi][empty]`): entartete Rechtecke, Kreise, Ellipsen, Polygone ohne oder
    mit identischen Punkten, Linien ohne Dicke, Splines mit zu wenigen Punkten,
    leerer Text, Texturen mit ungueltiger Quelle, Meshes ohne Geometrie, Primitive
    mit Segmentzahl 1, Null-Skalierung, leere Frames und Batches nach `clear()`.
  - Kein Aufruf bricht ab. Instanzen ohne Geometrie erreichen den Frame nicht, und
    die 2D-Statistik entspricht genau dem eingereichten Batch.
  - Dabei behoben: ein leerer 3D-Frame setzte `Render3dStats` und die
    Draw-Bereiche nicht zurueck, sondern meldete die des vorherigen Frames.
  - Dabei behoben: der 2D-`GpuTimer` war `thread_local` und benutzte nach einer
    Fensterneuanlage die Query-Namen des zersterten Kontexts
    (`GL_INVALID_OPERATION`, 56 Meldungen im vollen Lauf). Er ist jetzt Mitglied
    von `Render2dDevice` und damit pro Kontext zu Hause.

### Umgesetzt in der siebenten Runde

- **T19/T20 Linienstil in der oeffentlichen API:**
  - `include/sgl/LineStyle.hpp`: `LineCap` (Butt, Square, Round), `LineJoin`
    (Miter, Bevel, Round) und `LineStyle` (Breite, Cap, Join, `miterLimit`,
    `dashed`, `dashLength`, `gapLength`). Erreichbar ueber
    `sgl/Render2d.hpp`, `sgl/StaticBatch2d.hpp` und `sgl/ShapeMeshes.hpp`.
  - Breite <= 1 bleibt `GL_LINES` ohne Cap, Join oder Masche; erst ab Breite > 1
    wird der Zug als Dreiecksstreifen expandiert.
  - `LineStyle`-Ueberladungen stehen neben den bestehenden
    `f32 thickness`-Ueberladungen und haben bewusst keinen Standardwert, damit
    dreistellige Aufrufe nicht mehrdeutig werden.
  - Kantenglaettung kommt aus MSAA; ein Distanz-Shader fuer Linien ist nicht
    vorgesehen.
  - `tests/test_line_style.cpp` (`[lines][style]`, `[lines][style][staticbatch]`).

- **Gemeinsame Strich-Tessellation (`sgl::detail`):**
  - `src/gl/StrokeTessellate.hpp` und `src/gl/StrokeTessellate.cpp` mit
    `StrokeGeometry`, `TessellateStroke(points, closed, style, out)`,
    `IsThinStroke()` und `WithWidth()`.
  - Duplikatfreie Pfade, Miter ueber die Winkelhalbierende mit
    `miterLimit`-Uebergang zum Bevel, geteilte Aussenseite bei Bevel und Round,
    Sonderfall Kehre (~180 Grad), Segmente als Streifen, Bevel als Dreieck,
    Round als Kreisbogen (maximal 15 Grad pro Segment), Caps als Halbkreis,
    Strichmuster nach Bogenlaenge mit Nahtzusammenfassung bei geschlossenen
    Zuegen.
  - `src/gl/Render2d.cpp` (dynamisch) und `src/gl/ShapeMeshes.cpp` (statisch)
    nutzen denselben Tessellator, damit statische und dynamische Linien gleich
    aussehen.

- **T18/T26 Statische Linien als 3D-Meshes:**
  - `BuildLineMesh(from, to, style)`, `BuildPolylineMesh(points, style, closed)`
    und `BuildSplineStrokeMesh(points, style, catmullRom, segmentsPerCurve)`:
    dieselbe Kurve wie `BuildSplineMesh`, aber als expandierter Linienzug statt
    als Band mit Bogenlaengen-UVs.
  - `ShapeDescription` ersetzt `thickness` durch `LineStyle style` und kennt
    `closed` und `stroked`; `ShapeKind3d` bekommt `Line` und `Polyline`.
    `ShapeMeshCache3d::KeyHash` mischt die Stilfelder einzeln, damit gleicher
    Umriss mit anderem Stil nicht dasselbe Mesh wird.
  - ECS-Fabriken `engine::ShapeRenderer::line`, `polyline` und `splineStroke`;
    die Records laufen wie jede andere Form durch `makeShapeRecord()`, den
    Form-Mesh-Cache und den Geometrie-Pool.
  - `StaticBatch2d` speichert den Stil pro Kommando und kennt neu
    `addPolygonOutline` (`Command::Type::PolygonOutline`).
  - `tests/test_shape_meshes.cpp` (`[shapes][meshbuilder][lines]`,
    `[shapes][meshbuilder][lines][polygon]`, `[shapes][meshbuilder][lines][spline]`)
    und `tests/test_shape_renderer.cpp` (`[engine][extract][lines]`,
    `[engine][rendersystem][lines]`).

- **T04/T05 Szenenwechsel-Dauerlauf gegen die Pool-Grenzen:**
  - `tests/test_render_cache.cpp` (`[render3d][cache][churn]`): 60 Frames, 48
    verschiedene Meshes, pro Frame 8 Instanzen aus einer gleitenden Fensterfolge.
  - Der Pool bleibt bei `maxPoolMeshes` (lebende Meshes eines Frames duerfen die
    Grenze voruebergehend ueberschreiten), die Kapazitaet bleibt nahe
    `maxPoolBytes`, pro Frame passiert hoechstens ein Neuaufbau, und nach der
    Karenzzeit bleibt genau ein Eintrag.
  - Erkenntnis: die Compaction greift bei diesem Dauerlauf nicht - der Pool bleibt
    klein genug, dass weder die Fragmentierungsregel noch die Bytegrenze
    anschlagen. Compaction ist weiterhin nur im Bytegrenzen-Test abgedeckt.

- **T07/T09 Gruppennummern sind ueber Szenenwechsel stabil:**
  - `tests/test_shape_renderer.cpp` (`[engine][rendersystem][groups]`): bestehende
    Mesh/Material-Paare behalten ihre Gruppennummer, wenn eine Entity verschwindet
    und eine andere mit derselben Beschreibung dazukommt; ein neues Paar bekommt
    eine neue Nummer, ohne dass die bestehenden wandern.
  - Erkenntnis: die Hinweise senken die Batch-Layout-Rebuilds nicht, weil der
    Layout-Schluessel aus Batch-Id, Revision und Instanzanzahl besteht. Stabil ist
    die Draw-Reihenfolge: die GPU-Bereiche in `GetRender3dDrawRanges()` bleiben
    denselben Gruppen zugeordnet.

- **T31/T32 Material- und Form-Aenderung getrennt gemessen:**
  - `tests/test_shape_renderer.cpp` (`[engine][rendersystem][material]`): eine
    Material-Aenderung erhoeht nur `materialUploads`; `geometryPoolMeshes`,
    `geometryPoolAppends` und `geometryPoolUpdates` bleiben gleich.
  - Der Linien-Stil-Test zeigt die Gegenseite: eine Stil-Aenderung erzeugt genau
    eine neue Pool-Range ohne Pool-Neuaufbau.

- **T27–T30 Primitive, Formen und Meshes in getrennten Draw-Gruppen:**
  - `tests/test_shape_renderer.cpp` (`[engine][rendersystem][batchsplit]`): zwei
    Wuerfel, eine Kugel mit eigener Segmentzahl, ein Rechteck, eine geschlossene
    Polylinie und ein eigenes Mesh-Asset ergeben sechs Instanzen in genau funf
    Draw-Bereichen mit funf Pool-Meshes (`Cube`, `Sphere`, `rectangle`,
    `polyline`, `custom triangle`).
  - Beide Wuerfel teilen das Primitive-Cache-Mesh und eine Gruppe
    (`instanceCount == 2`), die Kugel trifft genau `GetPrimitiveMesh3d(Sphere,
    12, 6)`, und `ExtractSystem::groupCount()` ist gleich der Anzahl der
    GPU-Bereiche.
  - Erkenntnis: eine eigene `PrimitiveBatch3d`-Klasse ist nicht noetig -
    unterschiedliche Meshes trennen die Draw-Calls bereits. Der
    Frame-Layout-Treffer umgeht `EnsureMeshes()` ganz, zaehlt also keine
    `geometryPoolCacheHits`; getestet wird der Treffer ueber
    `frameLayoutCacheHits`.

- **Beispiele mit Linienstil und Linien-Meshes:**
  - `examples/2d/2d_ecs.cpp`: Gratlinie mit `LineJoin::Round`, gestrichelte
    Weglinie (`LineCap::Round`, `dashLength`/`gapLength`) und Polygon-Umriss
    (`addPolygonOutline`) im statischen 2D-Batch.
  - `examples/3d/3d_ecs.cpp`: Levelrand als geschlossene Polylinie
    (`LineJoin::Round`), zwei Leitlinien mit Strichmuster (ein Mesh, eine
    Pool-Range, zwei Instanzen) und eine Catmull-Rom-Kurve als `splineStroke`.

### Umgesetzt in der achten Runde

- **T04/T05 geplanter Compaction-Zeitpunkt des Geometrie-Pools:**
  - `Render3dSettings::poolCompactionFrames` (Standard 240, 0 = nur nach
    Fragmentierungsregel oder Bytegrenze): alle so vielen Frames wird der Pool
    kompakt neu aufgebaut, wenn mindestens ein Viertel des Raums tot ist und der
    tote Raum eine Mindestgroesse hat (256 Vertex- oder 512 Index-Elemente).
  - `GeometryPool3d::compactions`/`lastCompaction` zaehlen diese Neuaufbauten und
    merken sich den Zeitpunkt, damit das Intervall nicht pro Frame neu beginnt.
  - `RebuildPool()` gibt Kapazitaet zurueck: liegt sie mehr als das Doppelte ueber
    dem kompakten Inhalt (plus 1024 Elemente Headroom), sinkt sie auf den Inhalt
    plus Headroom. Bisher blieb die Kapazitaet auf dem Hochstand stehen.
  - Statistik: `geometryPoolCompactions`, `compact=` in `FormatRender3dStats()`.
  - `tests/test_render_cache.cpp` (`[render3d][cache][compaction]`): Phase A ohne
    Intervall laesst den Pool ueber 32 Frames wachsen (nur ein Neuaufbau, viele
    Anhaengungen), Phase B mit Intervall 8 verdichtet regelmaessig - jeder
    Neuaufbau ist ein Intervall-Compaction - und die Kapazitaet bleibt deutlich
    unter der ohne Intervall.

- **T34/T35/T36 mit geladenen Assets (`tests/test_draw_assets.cpp`):**
  - `[drawapi][assets][model]`: `character.glb` durch einen persistenten
    `Batch3d`. Erster Frame: ein Pool-Neuaufbau, keine Cache-Treffer. Danach:
    keine Rebuilds, keine Anhaengungen, keine Updates, dafuer
    `frameLayoutCacheHits`; `geometryPoolMeshes` ist genau die Anzahl der
    Modell-Meshes, und jeder Draw-Bereich liegt auf einem Modell-Mesh.
  - `[drawapi][assets][model][ecs]`: `zombie.fbx` (mehrere Meshes) als statische
    ECS-Instanzen, zwei Instanzen pro Modell-Mesh. Der Pool waechst pro Mesh,
    nicht pro Instanz (`geometryPoolMeshes == Anzahl Modell-Meshes` bei acht
    Instanzen), der dynamische Batch bleibt leer.
  - `[drawapi][assets][text3d]`: 3D-Text aus der eingebetteten Schrift
    (`GetDefaultFontData()`). Derselbe Text an zwei Entities: ein Mesh-Cache-
    Eintrag, zwei Instanzen, ein Pool-Mesh. Ein geaenderter Text haengt genau ein
    Mesh an, ohne den Pool neu aufzubauen; entfaellt die Entity, verschwindet das
    Mesh nach der Karenzzeit (`geometryPoolEvictions`).

- **Statischer 3D-Text im persistenten Batch:**
  - `RenderSystem::collectStaticText3d()` sammelt `Text3d`-Entities mit
    `StaticRender` und haelt ihre Meshes per `shared_ptr` am Leben; die Signatur
    aus Mesh, Material, Transform und Anzahl entscheidet, ob der persistente
    Batch neu gebaut wird.
  - `rebuildStaticBatch3d()` fuegt die Textinstanzen denselben Sortier- und
    Gruppenlauf an wie die statischen ECS-Records: gleiche Instanzplaetze,
    gleiche Delta-Uploads, gleiche Gruppenreihenfolge. `collectText3d()`
    uebernimmt nur noch dynamische Texte.
  - `tests/test_render_system_text3d.cpp` (`[engine][rendersystem][text3d][static]`):
    statischer und dynamischer Text trennen sich in die beiden Batches,
    unveraenderte Frames bauen den Batch nicht erneut auf, ein geaenderter Text
    erhoeht `staticBatchRebuilds()` genau um eins.
  - `examples/3d/3d_ecs.cpp`: der 3D-Text traegt jetzt `StaticRender`.

- **Frame-Einstellungen erreichen die Engine:**
  - `RenderSystem::onRender()` uebernimmt `graph.getSettings()` als Basis, bevor
    Kamera und Lichter aus der Szene gefuellt werden. Pool-Einstellungen aus
    `graph.beginFrame(settings)` (`meshGraceFrames`, `maxPoolMeshes`,
    `maxPoolBytes`, `poolCompactionFrames`) galten bisher nur fuer direkt
    eingereichte Batches.

- **Inhaltart pro Draw-Gruppe (`sgl/RenderContent.hpp`):**
  - `RenderContentKind`: `Unknown`, `Primitive`, `Shape`, `MeshAsset`, `Text`.
  - `Batch3d::Instance::kind` und `addInstance(..., group, kind)`,
    `CommandGroup::kind`, `DrawRangeInfo3d::contentKind`: der Hinweis reicht von
    der Extraktion bis in die GPU-Diagnose.
  - Engine-seitig: `RenderInstanceRecord::kind` und `DrawGroup::kind`;
    `ExtractSystem` setzt `MeshAsset` (MeshRenderer), `Primitive`
    (PrimitiveRenderer) und `Shape` (ShapeRenderer), `RenderSystem` setzt `Text`.
  - Der Frame-Content-Key mischt die Inhalte der Instanzen: eine geaenderte
    Inhaltart verwirft das gecachte Frame-Layout.
  - Tests: `[engine][rendersystem][contentkind]` (Engine-Gruppen und
    GPU-Bereiche mit Primitive, Form, Mesh-Asset und Text), `[drawapi][kind]`
    (direkte Instanzen, ohne Hinweis `Unknown`), und
    `[engine][rendersystem][batchsplit]` prueft den Inhalt jeder Gruppe mit.

### Umgesetzt in der neunten Runde

- **T27–T30 Kachelebene als ein persistentes Mesh:**
  - `ShapeKind3d::Tilemap`, `ShapeTile` (Zielrechteck, `uvMin`, `uvMax`) und
    `ShapeDescription::tiles`; Kacheln gehoeren zu `operator==` und zum
    Form-Hash, gleiche Kacheln sind dieselbe Beschreibung.
  - `BuildTilemapMesh(tiles)`: vier Vertexe und sechs Indizes pro Kachel, die
    Kachel-UVs bleiben die Quellen-UVs, Kacheln ohne Flaeche entfallen.
    `MakeShapeTiles(origin, tileSize, columns, rows, sources, textureSize)`
    uebersetzt einen row-major Kachelplan in normalisierte UVs.
  - ECS: `engine::ShapeRenderer::tilemap(tiles, material)`. Die Albedo-Textur
    kommt aus dem Material, die Ebene ist eine Pool-Range und wird ueber
    Instanzen vervielfaeltigt - `StaticBatch2d::addTilemap` bleibt der
    Kommando-Pfad fuer 2D-Ebenen.
  - `RenderContentKind::Textured` kennzeichnet solche Gruppen.
  - Tests: `[shapes][meshbuilder][tilemap]` und
    `[engine][rendersystem][tilemap]` (eine Ebene, zwei Instanzen, ein Pool-Mesh,
    eine Draw-Gruppe, 24 Indizes, Frame-Layout-Treffer ohne Pool-Aenderung,
    neue Kachel = ein Append).

- **T19/T20 duenne Linien als echte Linien im 3D-Pfad:**
  - `BuildLineSegmentsMesh()` und `BuildPolylineSegmentsMesh()`: ein Vertex pro
    Punkt, je zwei Indizes pro Segment, entartete Segmente entfallen.
  - `BuildShapeMesh3d()` waehlt nach Stil: Breite <= 1 ergibt eine Linienliste
    (`line segments`, `polyline segments`, `spline segments`), Breite > 1 bleibt
    das Maschenband mit Cap, Join und Strichmuster.
  - Duennes Strichmuster bleibt eine Linienliste: `BuildDashedSegmentsMesh()`
    zerlegt die Punktkette nach Bogenlaenge in Striche, wie der 2D-Tessellator.
  - `RenderContentKind::Line` traegt die Topologie von der Extraktion bis in die
    Draw-Gruppe. Linien-Instanzen sortieren ans Ende, ihre Gruppen schliessen die
    Kommandoliste ab, `lineCommandStart` (Frame und Frame-Layout) merkt die
    Grenze: der Bindless-Pfad zeichnet in zwei Aufrufen (`GL_TRIANGLES`, dann
    `GL_LINES`), der klassische Pfad und die Schattenpaelle waehlen pro Gruppe.
  - Eine Draw-Gruppe endet auch an der Inhaltart, damit dasselbe Mesh als Flaeche
    und als Linienzug getrennt gezeichnet wird.
  - Tests: `[shapes][meshbuilder][segments]` und
    `[engine][rendersystem][lines][thin]`.

### Umgesetzt in der zehnten Runde

- **MeshFont als Datei-Asset (T02, T36):**
  - Test `[drawapi][assets][text3d][file]`: `.sglfont` aus der eingebetteten
    Schrift backen (`saveBinary`), mit `Font3d::FromFile` laden und ueber
    `AssetRegistry` mit stabiler AssetId fuehren.
  - Die geladene Font laeuft wie jedes andere Asset durch den persistenten
    Textpfad: ein Mesh-Cache-Eintrag, ein Pool-Mesh, Frame-Layout-Treffer ohne
    Pool-Aenderung.

- **T34 Compaction-Bilanz pro Puffer in Bytes:**
  - Die Intervall-Entscheidung gewichtet toten und lebenden Raum pro Puffer in
    Bytes (`deadVertexBytes` gegen `liveVertexBytes`, `deadIndexBytes` gegen
    `liveIndexBytes`), mit 16 KiB Untergrenze pro Puffer.
  - Ein dichter Index-Puffer ueberdeckt einen fragmentierten Vertex-Puffer nicht
    und umgekehrt; verdichtet wird weiterhin gemeinsam in einem `RebuildPool()`.
  - Test `[render3d][cache][compaction][balance]`: 570 tote Indizes verdichten
    nicht (alte Indexregel haette verdichtet), 19200 tote Vertex-Bytes
    verdichten; Kapazitaet wird zurueckgegeben. Der bestehende
    Compaction-Test bleibt mit gleicher Frequenz gruen.

- **T31 Draw-Modus und Schattenentscheidung in der Diagnose:**
  - `RenderDrawMode3d` (`Triangles`, `Lines`) in `sgl/Render3d.hpp`;
    `DrawRangeInfo3d::drawMode` und `DrawRangeInfo3d::castsShadow` kommen aus
    der Draw-Gruppe des Frames.
  - Linien schreiben Tiefen nur, wenn ihr Material Schatten wirft
    (`Material::setCastsShadow` -> `CommandGroup::castsShadow` ->
    Schattenpass).
  - Tests: `[engine][rendersystem][lines][thin]` (Draw-Modus und
    Schattenentscheidung pro Bereich) und
    `[drawapi][assets][text3d][file]` (Text-Bereich mit `Triangles`).

### Umgesetzt in der elften Runde

- **T19/T20 MSAA-unabhaengiges Linien-AA:**
  - `LineStyle::antialias` (Standard `true`) schaltet die Glaettung dicker
    2D-Linien im Fragment-Shader.
  - `StrokeGeometry::local` traegt die normierte Querkoordinate; der Renderer
    waehlt Modus 5 (AA) oder Modus 0 (harte Kante).
  - Duenne Linien und statische 3D-Linienmeshes bleiben bei MSAA.
  - Test `[lines][style][aa]`.

- **T25/T26 Farb-Raster als persistentes Mesh:**
  - `ShapeKind3d::Raster`, `BuildRasterMesh` und `ShapeRenderer::raster`.
  - `MeshVertex` traegt jetzt eine Vertex-Farbe (`getColor`/`setColor`,
    `ColorOffset`); der 3D-Shader multipliziert die Albedo damit.
  - `StaticBatch2d::addRaster` nutzt denselben Builder.
  - Tests `[shapes][meshbuilder][raster]` und `[engine][rendersystem][raster]`.

- **T25/T26 2D-Batch auf Basis derselben Meshes:**
  - `DrawMesh2d` (texturiert und untexturiert) und `StaticBatch2d::addMesh`.
  - `StaticBatch2d::addTilemap`/`addRaster` bauen ueber
    `BuildTilemapMesh`/`BuildRasterMesh`.
  - `ShapeTile` traegt einen optionalen Tint als Vertex-Farbe.
  - Test `[render2d][staticbatch][mesh]`.

- **T18–T26 Batch-Klassifikation:**
  - `Render2dCommandKind` (`Shape`, `Line`, `Textured`, `Text`),
    `Batch2d::getCommandKind()`.
  - Der Renderer gruppiert nach Art und fuehrt `shapeCommands`, `lineCommands`,
    `texturedCommands`, `textCommands` sowie die entsprechenden Batch-Zaehler.
  - Test `[render2d][batches]`.

- **Single-Window-Smoke-Test:**
  - Fenster -> `InputState` -> Gameplay-System -> 3D-Mesh + 2D-Hintergrund + HUD.
  - Test `[window][smoke]`.

### Verifikation

- `cmake --build cmake-build-debug` erfolgreich.
- `ctest --test-dir cmake-build-debug --output-on-failure` erfolgreich.
- Gezielte Tests:
  - `[engine][inputsystem]`: bestanden.
  - `[window][mainwindow]`: bestanden.
  - `[meshfont][binary]`: bestanden.
  - `[engine][rendersystem]`: bestanden.
  - `[engine][extract]`: bestanden.
  - `[render2d][staticbatch]`: bestanden.
  - `[render2d][appendbatch]`: bestanden.
  - `[render3d][textmesh][cache]`: bestanden.
  - `[render3d][primitivecache]`: bestanden.
  - `[render3d][cache][material]`: bestanden.
  - `[engine][rendersystem][text3d]`: bestanden.
  - `[engine][rendersystem][static2d]`: bestanden.
  - `[engine][rendersystem][staticbatch3d]`: bestanden.
  - `[engine][extract][assetids]`: bestanden.
  - `[engine][rendersystem][drawgroups]`: bestanden.
  - `[render3d][cache]` (inklusive `[staticbatch]`, `[material]`, `[batchlayout]`,
    `[info]`, `[framelayout]`, `[poolgrowth]`, `[assetids]` und `[assetrebind]`):
    bestanden.
  - `[render2d][staticbatch][tilemap]` und `[render2d][staticbatch][raster]`:
    bestanden.
  - `[render3d][cache][instancebuffer]` und
    `[engine][rendersystem][instancecache]`: bestanden.
  - `[render3d][primitive]`, `[engine][extract][primitive]`,
    `[engine][rendersystem][primitive]`: bestanden.
  - `[engine][instancebuffer],[engine][drawgroups],[engine][slots],[assets][registry],[render3d][cache][persistent]`: bestanden.
  - `[render2d][cache]`: bestanden.
  - `[render3d][cache][eviction]`: bestanden.
  - `[shapes][meshbuilder]`: bestanden.
  - `[render3d][cache][slotupload]`: bestanden.
  - `[render3d][cache][poolcap]`: bestanden.
  - `[render3d][cache][poolbytes]`: bestanden.
  - `[render3d][cache][drawranges]` und `[render3d][cache][drawranges][hit]`:
    bestanden.
  - `[engine][extract][shapes]` und `[engine][rendersystem][shapes]`: bestanden.
  - `[grouphint]` (`[render3d][cache][grouphint]` und
    `[engine][rendersystem][grouphint]`): bestanden.
  - `[render3d][cache][instancebytes]`: bestanden.
  - `[drawapi]` (`[drawapi][2d]`, `[drawapi][3d]`, `[drawapi][empty]`): bestanden.
  - `[lines]` (`[lines][style]`, `[lines][style][staticbatch]`): bestanden.
  - `[shapes][meshbuilder]` inklusive Linien, Polylinien und Spline-Linienzuege:
    bestanden.
  - `[engine][extract][lines]`, `[engine][rendersystem][lines]`,
    `[engine][rendersystem][material]`, `[engine][rendersystem][groups]`:
    bestanden.
  - `[render3d][cache][churn]`: bestanden.
  - `[engine][rendersystem][batchsplit]`: bestanden.
  - `[render3d][cache][compaction]`: bestanden.
  - `[drawapi][assets]` (`[drawapi][assets][model]`,
    `[drawapi][assets][model][ecs]`, `[drawapi][assets][text3d]`): bestanden.
  - `[engine][rendersystem][text3d]` und
    `[engine][rendersystem][text3d][static]`: bestanden.
  - `[engine][rendersystem][contentkind]` und `[drawapi][kind]`: bestanden.
  - `[shapes][meshbuilder][tilemap]` und `[engine][rendersystem][tilemap]`:
    bestanden.
  - `[shapes][meshbuilder][segments]` und `[engine][rendersystem][lines][thin]`:
    bestanden.
  - `[render3d][cache][compaction][balance]` und
    `[drawapi][assets][text3d][file]`: bestanden.
  - `[lines][style][aa]`: bestanden.
  - `[shapes][meshbuilder][raster]` und `[engine][rendersystem][raster]`:
    bestanden.
  - `[render2d][staticbatch][mesh]`, `[render2d][batches]` und
    `[window][smoke]`: bestanden.
  - Voller Lauf: 364 Testfaelle, 10240 Assertions ohne Fehlschlag und ohne
    OpenGL-Fehler; DISPLAY-abhaengige Tests laufen mit gesetztem DISPLAY und
    werden ohne Display uebersprungen.

### Status und bewusste Grenzen

Alle 38 Aufgaben des Plans haben einen umgesetzten Status. Die folgenden Punkte
sind eingeordnete Grenzen und optionale Erweiterungen, keine offenen Aufgaben:

- T04/T05: AssetIds sind in den GPU-Cache-Eintraegen, in der Diagnose und als
  zweiter Index (`byAsset`, `materialAssets`) nutzbar. Karenzzeit
  (`meshGraceFrames`), Eviction (`PrunePool()`), Obergrenzen der Anzahl
  (`maxPoolMeshes`) und der Bytes (`maxPoolBytes`) samt Compaction und das
  Aufraeumen des AssetId-Index sind umgesetzt, ebenso die Bytegrenze der
  persistenten Instanzpuffer (`maxInstanceBytes`, `instBytes=`), der
  Szenenwechsel-Dauerlauf (`[render3d][cache][churn]`) und der geplante
  Compaction-Zeitpunkt (`poolCompactionFrames`, `compact=`) samt
  Kapazitaetsrueckgabe in `RebuildPool()` sind umgesetzt. Die Compaction-Entscheidung
  ist jetzt pro Puffer in Bytes gewichtet (16-KiB-Untergrenze pro Puffer;
  `[render3d][cache][compaction][balance]`): ein dichter Index-Puffer ueberdeckt
  einen fragmentierten Vertex-Puffer nicht und umgekehrt.
- T07/T09: statische ECS-Records laufen über einen persistenten `Batch3d`, dessen
  Layout-Cache, den Frame-Layout-Cache und persistente Instanz-SSBOs; eine
  unveränderte Szene lädt keine Instanzdaten mehr hoch, und eine geaenderte
  Instanz lädt nur ihre Matrix nach (`setInstanceTransform`, `slotUpload=`).
  Engine-Gruppen (`groupCount()`) und Renderer-Gruppen (`stats.batches`) sind
  getestet, ebenso die getrennten `baseVertex`-Ranges der Meshes und die Abbildung
  auf `glDrawElementsBaseVertex`-Bereiche (`GetRender3dDrawRanges()`). Die
  Engine-Gruppen bestimmen jetzt die Reihenfolge: stabile Gruppen-Hinweise
  (`groupIndexFor()`, `addInstance(..., group)`, `DrawRangeInfo3d::group`) ersetzen
  die Sortierung nach Objektadresse. Die direkte Kommandouebernahme der Engine in
  den Frame bleibt eine bewusste Nicht-Aufgabe: Hinweis und Gruppe sind
  deckungsgleich, ein zweiter Kommandopfad braechte keinen Mehrwert.
- T34/T35: Der Geometrie-Pool wächst inkrementell, Mesh-Ranges bleiben über
  Karenzzeiten stabil und werden danach freigegeben. Der Dauerlauf ueber 60 Frames
  mit 48 verschiedenen Meshes haelt den Pool bei `maxPoolMeshes` und die
  Kapazitaet nahe `maxPoolBytes`; der Compaction-Zeitpunkt verdichtet toten Raum
  zusaetzlich (`[render3d][cache][compaction]`). Model- und Font-Assets sind
  getestet: ein geladenes Modell wird einmal hochgeladen und danach nur aus dem
  Pool gezeichnet (`[drawapi][assets][model]`, `[drawapi][assets][model][ecs]`),
  ebenso der 3D-Text der eingebetteten Schrift (`[drawapi][assets][text3d]`) und
  eine gebackene MeshFont-Datei als geladenes Asset mit Registry-AssetId
  (`[drawapi][assets][text3d][file]`).
- T19/T20: Linienstil ist oeffentlich (`LineStyle`, `LineCap`, `LineJoin`,
  `miterLimit`, Strichmuster) und wirkt in der dynamischen 2D-API, in
  `StaticBatch2d` und in den statischen Form-Meshes. Duenne Linien bleiben
  `GL_LINES`, dicke werden uiber denselben Tessellator expandiert. Neu:
  `LineStyle::antialias` (Standard `true`) glaettet dicke 2D-Linien im
  Fragment-Shader ueber die interpolierte Querkoordinate (`StrokeGeometry::local`)
  und ist damit MSAA-unabhaengig; `antialias = false` liefert harte Kanten.
  Duenne Linien und statische 3D-Linienmeshes nutzen weiterhin MSAA
  (`[lines][style][aa]`).
- T18–T26: `StaticBatch2d` baut Kachelplaene, Farb-Raster und statische Formen;
  der 2D-Renderer haelt GPU-Geometrie pro Batch, der Per-Frame-Geometrie-Ring ist
  fuer 2D ersetzt. Linien und Polylinien haben Stile bis in die statischen
  Kommandos (`addPolygonOutline`). Der Renderer klassifiziert Kommandos jetzt
  explizit als `Shape`, `Line`, `Textured` oder `Text`
  (`Render2dCommandKind`, `Batch2d::getCommandKind()`), gruppiert Draw-Calls
  zusaetzlich nach dieser Art und fuehrt `shapeCommands`/`lineCommands`/
  `texturedCommands`/`textCommands` sowie `shapeBatches`/`lineBatches`/
  `texturedBatches`/`textBatches` in `Render2dStats`.
- T25/T26: statische Formen sind als `sgl::Mesh` gebaut, gecacht
  (`ShapeMeshCache3d`) und ueber die ECS-Komponente `ShapeRenderer` instanziiert.
  Linien sind persistente Form-Meshes (`BuildLineMesh`, `BuildPolylineMesh`,
  `BuildSplineStrokeMesh`, `BuildLineSegmentsMesh`, `BuildPolylineSegmentsMesh`,
  `ShapeRenderer::line`, `polyline`, `splineStroke`). Kachelplaene sind ein
  Mesh pro Ebene (`ShapeKind3d::Tilemap`, `BuildTilemapMesh`, `MakeShapeTiles`,
  `ShapeRenderer::tilemap`). Farb-Raster sind jetzt ebenfalls persistent:
  `ShapeKind3d::Raster`, `BuildRasterMesh` mit Vertex-Farben und
  `ShapeRenderer::raster`; der 2D-Pfad nutzt denselben Builder
  (`StaticBatch2d::addRaster`). Gebackene Meshes koennen direkt in einen
  2D-Batch wandern (`DrawMesh2d`, `StaticBatch2d::addMesh`); `addTilemap` und
  `addRaster` bauen ihre Geometrie ueber `BuildTilemapMesh`/`BuildRasterMesh`
  und teilen sie damit mit dem 3D-Pfad.
- T27–T30: PrimitiveCache3d ist getestet und ueber `GetPrimitiveMesh3d()`
  oeffentlich; `PrimitiveRenderer` ist in ExtractSystem/RenderSystem integriert.
  Die Trennung von Primitiven, Formen und Mesh-Assets ist gemessen: sechs
  Instanzen werden zu funf Draw-Bereichen mit funf Pool-Meshes, gleiche
  Primitivart und gleiche Formbeschreibung verschmelzen, `groupCount()`
  entspricht der Anzahl der Bereiche. Eine eigene `PrimitiveBatch3d`-Klasse ist
  damit nicht noetig. Die Inhaltart ist sichtbar und wirkt: `RenderContentKind`
  (`Primitive`, `Shape`, `MeshAsset`, `Text`, `Textured`, `Line`) steckt in den
  Engine-Gruppen (`DrawGroup::kind`) und in den GPU-Bereichen
  (`DrawRangeInfo3d::contentKind`); `Textured` kennzeichnet Kachelebenen, `Line`
  entscheidet ueber den Draw-Modus. Der Draw-Modus ist jetzt selbst ablesbar:
  `RenderDrawMode3d` (`Triangles`, `Lines`) und `DrawRangeInfo3d::drawMode` nennen
  ihn pro Bereich, `DrawRangeInfo3d::castsShadow` die Schattenentscheidung des
  Materials.
- T36: Die Zeichen-API ist headless regressionsgetestet: entartete 2D-Formen,
  Linien, Splines, Polygone, leerer Text, ungueltige Texturquellen, Meshes ohne
  Geometrie, Primitive mit Segmentzahl 1, Null-Skalierung, leere Frames und
  geleerte Batches (`tests/test_draw_api.cpp`). Kein Aufruf bricht ab, und die
  Statistik passt zum Eingereichten. Die Asset-Faelle sind ebenfalls getestet:
  geladene Modell-Meshes, 3D-Text der eingebetteten Schrift und eine gebackene
  MeshFont-Datei als geladenes Font-Asset mit `AssetRegistry`-Handle
  (`tests/test_draw_assets.cpp`).
- README: Single-Window-Architektur, statische/dynamische Renderpfade,
  ExtractSystem/InstanceBuffer/DrawGroups, 2D-Geometrie-Cache, Karenzzeit und
  Pool-Grenze, Delta-Instanz-Uploads und Formen (`ShapeMeshes`, `ShapeRenderer`)
  sind beschrieben.
