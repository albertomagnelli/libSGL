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

### T02 – Asset-Handle-Typen und Registry-Skeleton
**Ziel:** Stabile IDs für Meshes, Materialien, Texturen, Fonts.

**Schritte:**
1. `AssetId`/Handle-Typen definieren.
2. Leere `AssetRegistry` mit `add/find/remove`.
3. Refcount oder Generationen einbauen.

**Akzeptanz:** Handles sind kopierbar, Registry findet Assets, entfernte Assets liefern ungültige Handles.  
**Abhängig von:** T01  
**Größe:** S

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

### T05 – Mesh-Upload und Invalidierung
**Ziel:** Meshes hochladen und bei Datenänderung gezielt neu uploaden.

**Schritte:**
1. `UploadMesh(AssetId)` implementieren.
2. Revision/Datenzeiger prüfen.
3. Nur geändertes Mesh neu hochladen.

**Akzeptanz:** Unveränderte Meshes bleiben unangetastet; geändertes Mesh wird aktualisiert.  
**Abhängig von:** T04  
**Größe:** M

### T06 – Instance-Record und Layout
**Ziel:** Kompaktes Datenlayout für dynamische Instanzen.

**Schritte:**
1. `Instance { mat4 transform; u32 meshIndex; u32 materialIndex; u32 flags; }`.
2. Layout für SSBO/Vertex-Attribute festlegen.
3. CPU-/GPU-Größen dokumentieren.

**Akzeptanz:** Instanz kann Transform + Mesh + Material abbilden.  
**Abhängig von:** T02  
**Größe:** S

### T07 – Dynamischer InstanceBuffer
**Ziel:** Instanzdaten pro Frame hochladen, ohne Geometrie anzufassen.

**Schritte:**
1. RingBuffer oder persistent gemappten Buffer anlegen.
2. 3 Slots für Triple Buffering.
3. Upload nur der tatsächlich genutzten Daten.

**Akzeptanz:** 1.000 Instanzen ändern sich pro Frame, ohne Mesh-Upload.  
**Abhängig von:** T06  
**Größe:** M

### T08 – Draw-Gruppen-Builder
**Ziel:** Instanzen nach Mesh und Material gruppieren.

**Schritte:**
1. Gruppierung nach `(meshIndex, materialIndex)`.
2. Stabile Sortierung.
3. Gruppengrößen und Offsets berechnen.

**Akzeptanz:** Gleiche Meshes/Materialien landen in einer Gruppe.  
**Abhängig von:** T06  
**Größe:** M

### T09 – Per-Mesh instanced Draw
**Ziel:** Statische Geometrie mit dynamischen Instanzen zeichnen.

**Schritte:**
1. GpuMesh binden.
2. InstanceBuffer binden.
3. `glDrawElementsInstanced` pro Gruppe.

**Akzeptanz:** Statisches Mesh bleibt im VRAM; nur Instanzdaten ändern sich.  
**Abhängig von:** T04, T07, T08  
**Größe:** M

### T10 – Renderer-Frame-API
**Ziel:** Einheitlicher Frame-Ablauf.

**Schritte:**
1. `beginFrame`, `end3d`, `begin2d`, `end2d`, `present`.
2. Klare Zuständigkeit für Clear/Viewport.
3. Dokumentieren, was pro Frame passiert.

**Akzeptanz:** Minimales Programm rendert mit der neuen API einen Frame.  
**Abhängig von:** T03  
**Größe:** S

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

### T14 – Dirty Tracking
**Ziel:** Nur geänderte Instanzen aktualisieren.

**Schritte:**
1. `OnSet`-Observer für `Transform`/`MeshRef`.
2. `RenderDirty` setzen.
3. Optional `query.changed()`/`modified()` nutzen.

**Akzeptanz:** Unveränderte statische Instanzen werden nicht neu geschrieben.  
**Abhängig von:** T11  
**Größe:** M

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

### T16 – Slot-Allokation und Free-List
**Ziel:** Instanz-Slots bei Add/Remove verwalten.

**Schritte:**
1. `OnAdd`/`OnRemove`-Observer.
2. Free-List für Slots.
3. Swap-Remove für dynamische Instanzen.

**Akzeptanz:** Entities können zur Laufzeit erzeugt/zerstört werden, ohne Slots zu leaken.  
**Abhängig von:** T11  
**Größe:** M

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

### T19 – LineBatch2d (Basis)
**Ziel:** Linien und Polylinien als Quads zeichnen.

**Schritte:**
1. Linienexpansion.
2. Vertex-/Index-RingBuffer.
3. Grundlegende Breite und Farbe.

**Akzeptanz:** `DrawLine`/`DrawPolyline` funktionieren.  
**Abhängig von:** T10  
**Größe:** M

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

### T21 – TexturedBatch2d
**Ziel:** Texturen und Sprites effizient sammeln.

**Schritte:**
1. Textured Quads.
2. Gruppierung nach Textur/Bindless-Handle.
3. Tint/Flip/Origin.

**Akzeptanz:** `DrawTexture`/`DrawSprite` laufen über den Batch.  
**Abhängig von:** T10  
**Größe:** M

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

### T23 – Immediate2d-Kompatibilitätsschicht
**Ziel:** Bestehende Draw-Funktionen bleiben nutzbar.

**Schritte:**
1. `Immediate2d` mit Shape/Line/Textured/Text-Batches.
2. Bestehende API ruft diese Batches auf.
3. Kein persistenter Mesh-Zwang.

**Akzeptanz:** Alte 2D-Beispiele laufen ohne API-Bruch.  
**Abhängig von:** T18, T19, T21, T22  
**Größe:** S

### T24 – HUD-Pass
**Ziel:** HUD immer über der Szene zeichnen.

**Schritte:**
1. Eigener 2D-Pass nach 3D.
2. Klarer Depth-/Blend-State.
3. HUD-Text/Formen.

**Akzeptanz:** 2D- und 3D-Szenen können ein HUD rendern.  
**Abhängig von:** T23  
**Größe:** S

### T25 – Statische 2D-Builder
**Ziel:** Formen einmal backen.

**Schritte:**
1. `BuildRectangleMesh`, `BuildCircleMesh`, `BuildPolygonMesh`.
2. Optional Rounded Rect/Ellipse.
3. Rückgabe als Mesh/Asset.

**Akzeptanz:** Statische Formen werden nur einmal hochgeladen.  
**Abhängig von:** T04  
**Größe:** M

### T26 – Spline-Flattening und Baking
**Ziel:** Bezier/Catmull-Rom korrekt in Linien umsetzen.

**Schritte:**
1. Flattening mit fester/adaptiver Segmentzahl.
2. Dynamisch: in LineBatch.
3. Statisch: `BuildSplineMesh`.

**Akzeptanz:** `DrawBezierSpline`/`DrawCatmullRomSpline` funktionieren dynamisch und gebacken.  
**Abhängig von:** T19  
**Größe:** M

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

### T28 – PrimitiveBatch3d
**Ziel:** Primitive als Instanzen zeichnen.

**Schritte:**
1. `DrawCube(transform, color)` → Instanz.
2. Material-Override.
3. Gruppierung nach Primitive/Material.

**Akzeptanz:** Viele Primitive mit wenigen Draw-Calls.  
**Abhängig von:** T09, T27  
**Größe:** M

### T29 – MeshBatch3d
**Ziel:** Allgemeine Meshes instanziert zeichnen.

**Schritte:**
1. `DrawMesh(mesh, transform[, material])` → Instanz.
2. GpuMesh-Cache nutzen.
3. Statisch/dynamisch unterscheiden.

**Akzeptanz:** Statische Meshes bleiben persistent.  
**Abhängig von:** T09  
**Größe:** S

### T30 – Font3d-Text-Mesh-Cache
**Ziel:** Text-Meshes nicht jeden Frame neu bauen.

**Schritte:**
1. Cache-Key `(Font, Text, Size, Depth, Quality)`.
2. Reuse bei gleichem Text.
3. Optional LRU/Limit.

**Akzeptanz:** Statischer 3D-Text löst keinen Rebuild pro Frame aus.  
**Abhängig von:** T29  
**Größe:** M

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

### T33 – GPU-Culling
**Ziel:** CPU bei großen Szenen entlasten.

**Schritte:**
1. Instanzen in SSBO.
2. Compute-Frustum-Culling.
3. Indirect Count/Commands.

**Akzeptanz:** Sichtbarkeits-Culling läuft auf der GPU.  
**Abhängig von:** T32  
**Größe:** L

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

### T35 – Tests: dynamische Instanzen
**Ziel:** Sicherstellen, dass nur Instanzdaten aktualisiert werden.

**Schritte:**
1. Transform ändern.
2. Mesh-Upload-Zähler prüfen.
3. InstanceBuffer-Upload prüfen.

**Akzeptanz:** Mesh bleibt unverändert, Instanzdaten ändern sich.  
**Abhängig von:** T07, T15  
**Größe:** S

### T36 – Tests: Draw-API
**Ziel:** Alle 2D-/3D-Zeichenfunktionen abdecken.

**Schritte:**
1. Headless-Tests für Shapes/Lines/Text/Sprites.
2. Smoke-Tests für 3D-Primitive/Meshes.
3. Kein Crash bei leeren/ungültigen Daten.

**Akzeptanz:** Draw-API ist regressionstestbar.  
**Abhängig von:** T23, T28, T29  
**Größe:** M

### T37 – Debug-Overlay und Metriken
**Ziel:** Draw-Calls, Uploads, Instanzen sichtbar machen.

**Schritte:**
1. Zähler: Draw-Calls, Mesh-Uploads, Instance-Uploads.
2. Overlay im HUD.
3. Optional GPU-Timer.

**Akzeptanz:** Performance-Engpässe sind sichtbar.  
**Abhängig von:** T24  
**Größe:** M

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
