# libSGL → 2D/3D Game Engine — Detailplan

> **Hinweis (2026-12):** Das eigene Sparse-Set-ECS wurde vollständig durch
> **flecs v4.2** ersetzt. Die ECS-/Registry-/SystemScheduler-/Prefab-Abschnitte
> in diesem Dokument sind historisch und beschreiben nicht mehr den aktuellen
> Stand. Aktuell: `sgl::scene::Scene` besitzt eine `flecs::world`, Hierarchie
> über `ChildOf`, Systeme über flecs-Pipelines, Serialisierung über
> flecs-Meta + Editor-Schema-Adapter.

1. Leitprinzipien
2.  Kleine Aufgaben. Eine Aufgabe berührt höchstens 1 bis 3 Dateien und passt samt Kontext in ca. 128000k Token
3.  Jede Aufgabe endet mit einem Test. Kein Test, keine Erledigung. Kein Weitermachen bei roten Tests.
4.  Wissen steht im Repo, nicht im Kopf des Modells. Alles Gelernte wandert in notes/ und symbols.json.

**Ziel:** Aus `libSGL` (heute: GLFW-Ersatz + 2D/3D-Batching + Assets) eine vollständige, schlanke **2D- und 3D-Game-Engine** machen — erweiterbar, optimiert und an den richtigen Stellen vereinfacht.

**Projektpfad:** `C:\Users\cabs\CLionProjects\libSGL`  
**Toolchain:** CMake 3.25+, C++23, GLM, Ninja, Catch2 (vendored), vcpkg optional. Bauen immer mit `cmake --build build` und `ctest --test-dir build --output-on-failure`.

---

## 1. Goal (ein Satz)

Eine Engine, in der ein Spiel aus **Scene + Entity/Component + System** besteht, Assets über Handles/Manifest laufen, 2D- und 3D-Rendering über denselben Frame-Graph teilen, Physik/Input/Audio/UI als Systeme andocken und der Java-LevelEditor als Authoring-Tool nahtlos einspielt.

---

## 2. Aktueller Kontext / Annahmen

### Was bereits gut ist (nicht umbauen)

- Plattformsockel: `src/common/Backend.cpp`, `src/backend/{x11,wayland,win32,cocoa,null}` + `src/common/Window.cpp` (118/124 GLFW-Funktionen, `Error`+`std::expected`).
- GL-Loader `src/gl/GL.cpp` (OpenGL 4.6 Core, 656 Funktionen, Debug-Callback), `src/gl/GLState.cpp`, `src/gl/GpuTimer.cpp`, `src/gl/GpuDebug.hpp`.
- Batch-Renderer: `src/gl/Render2d.cpp` (`Batch2d`/`Render2d`, `glMultiDrawElements`, `DrawText`/`DrawTexture`/`DrawSprite`) und `src/gl/Render3d.cpp` (`Batch3d`/`Render3d`, Forward/Deferred, CSM, PBR, Bindless, GPU-Culling).
- Assets: `include/sgl/Resources.hpp` + `src/common/Resources.cpp` (`ResourceManager`, `ResourceCache<T>`, `AsyncResource<T>`, Manifest-JSON, Hot-Reload per Timestamp), `include/sgl/Image.hpp`, `src/gl/Texture.cpp`, `src/gl/Shader.cpp`, `src/gl/Material.cpp`, `src/gl/Model.cpp` (cgltf/ufbx/tinyobjloader).
- Spielschleife `include/sgl/App.hpp`/`src/common/App.cpp` (Fixed-Timestep), `include/sgl/Camera2d.hpp`, `include/sgl/Camera3d.hpp`, `src/gl/Noise.cpp`, `src/common/Time.cpp`, `include/sgl/Log.hpp`.
- Physik-Basis `include/sgl/Physics2d.hpp`, `include/sgl/Physics3d.hpp`, `include/sgl/DebugDraw.hpp` (nur Shapes/Raycasts/SweptAABB/MoveAndSlide, kein Solver).
- 2D extras: `src/gl/Sprite.cpp`, `src/gl/AnimatedSprite.cpp`, `src/gl/Tilemap.cpp`, `include/sgl/CollisionShape.hpp`, `include/sgl/Ui2d.hpp`, `include/sgl/TextLayout.hpp`.
- Audio `src/gl/Audio.cpp`/`AudioMixer.cpp` (miniaudio, Wave/Sound/Music/AudioStream).
- Tests 30 Dateien unter `tests/` (Catch2), CI `ci.yml` + `java-editor.yml`, `SGL_HEADLESS_RENDER_TESTS`, `.clang-format`/`.clang-tidy`.

### Annahmen

- C++23 bleibt, keine Abkehr von OpenGL 4.6 Core (Vulkan optional als Phase 8). macOS max 4.1 wird als `VersionUnavailable` behandelt.
- Keine Breaking Changes ohne `SGL_ENABLE_LEGACY_*`. Raylib-ähnliche freie Funktionen bleiben.
- Engine läuft auf demselben Build (kein zweites Repo). Neue Module heißen `src/engine/*` und `include/sgl/engine/*` + `include/sgl/ecs/*`, `include/sgl/scene/*` etc., damit `src/common`/`src/gl` nicht aufblähen.

---

## 3. Architektur / Proposed Approach

- **Kern bleibt unverändert:** `Window`/`Input`/`GL`/`Resources`/`Audio` bilden das Fundament. Darüber kommt eine **Engine-Schicht** (Scene, Entity, Components, Systems) — kein Rewrite des Sockels.
- **Ein Frame, ein Graph:** `Render2d` und `Render3d` werden von einem `FrameGraph`/`Renderer` orchestriert (HDR-Target, Shadow-Pässe, PostProcess, UI-Pass). `Batch2d`/`Batch3d` werden zu **Render-Queues**, die Systeme füllen.
- **Datengetrieben:** Manifest + Scene-JSON (oder `tools/leveleditor` → `.sgl/scene.json`) beschreiben Scenes; Prefabs/Entities über IDs; Hot-Reload bleibt Datei-Timestamp-basiert, später optional `inotify`/`ReadDirectoryChangesW`.

Kurz: *Sockel stabilisieren → Engine-Schicht (ECS/Scene/Transform/Animation) hinzufügen → Rendering/Physik/Audio an ECS hängen → Authoring+Pipeline schließen → Performance härten.*

---

## 4. API-Design — einfach, programmiererfreundlich, flexibel, einheitlich

> Dieser Abschnitt ist die Leitplanke für ALLE Tasks unten. Jede neue Datei prüft sich gegen diese Regeln. Bestehende Inkonsistenzen werden inkrementell angeglichen (kein Big-Bang-Bruch).

### 4.1 Leitprinzipien

1. **Eine Art, es richtig zu machen.** Für jede Aufgabe gibt es einen offensichtlichen, kurzen Pfad (High-Level) und einen expliziten Expertenpfad (Low-Level). Kein dritter Weg.
   - High: `Scene` + `Entity` + `Components` + `Engine::run()`
   - Low: `Window` + `Batch2d`/`Batch3d` + `Render2d`/`Render3d` direkt (bleibt erhalten)
2. **Keine Hidden Globals.** Alles hängt an einem `Window` oder `Scene`/`Engine`-Kontext. Freie Raylib-Funktionen (`GetMousePosition()`, `DrawRectangle()`) bleiben als *thin wrappers* um den aktiven Kontext, werden aber als `[[deprecated]]` markiert wenn sie Globals lesen. Neue Engine-KI nutzt nur `window.` / `scene.` / `engine.`.
3. **RAII + Move, kein `new`/`delete` im User-Code.** Alle GL-Ressourcen (`Texture2d`, `Shader`, `Framebuffer`, `Sound`) sind move-only, `isValid()` + Destruktor räumt auf. Kein `init()` + `shutdown()` pro Klasse.
4. **Fehler: `std::expected<T, Error>` überall — keine Ausnahmen im neuen Code.** Regel (ergänzt 0.2):
   - `Load`/`Create`/`Try*` → `std::expected<T, Error>` (oder `ResourceError`/`ModelError` wo bereits typisiert).
   - Wo heute `ImageError` Exception fliegt, kommt zusätzlich `TryLoad()` mit `expected`; die Exception-Variante bleibt Wrapper.
   - Setter/Getter, die nicht scheitern können, liefern `void`/`T&` — nie `bool`.
   - Fehler tragen `code` + `message` + optional `path` (siehe `Error.hpp` / `ResourceErrorCode`).
5. **Handles sind leichtgewichtig, Ownership ist explizit.** `ResourceHandle<T>` (bereits vorhanden: `shared_ptr` intern) bleibt. Neu: `Asset<T>`-Alias mit `operator->` + `operator bool`. Keine Rohausgabe von `GLuint`. Entity ist `struct { u32 id; u32 gen; }` — kopierbar, trivial vergleichbar.
6. **Builder statt 20-Parameter-Konstruktoren.** Komplexe Configs (`Render3dSettings`, `ShadowSettings`, `WindowHints`) bekommen Fluent-Builder:
   ```cpp
   auto settings = RenderSettings::build()
       .shadows(ShadowMode::Cascaded, {.maxDistance=150.f})
       .msaa(SampleCount::Four)
       .exposure(1.2f)
       .value();
   ```
   Builder sind `constexpr`-freundlich, validieren per `std::expected`, nie per Assert allein.
7. **Konsistente Namen (aus README/.clang-tidy, verbindlich):** `camelCase` Member, `PascalCase` Typen/freie Funktionen/statische Fabriken, `m_camelCase` Felder, `getX()`/`isX()`/`setX()`, `lower_case` Namespaces. Neue Headers folgen exakt diesem Schema — Abweichung bricht den Build (`readability-identifier-naming`).
8. **Modularer Umbrella.** `include/sgl/sgl.hpp` zieht *alles* (bleibt für Tutorials). Neu (Phase 7.5):
   - `sgl/core.hpp`     → `Window`, `Input`, `Time`, `Log`, `Types`
   - `sgl/graphics.hpp` → `GL`, `Shader`, `Texture`, `Material`, `Model`, `Render2d/3d`, `Framebuffer`
   - `sgl/engine.hpp`   → `ecs/*`, `scene/*`, `engine/*` (ECS, Systems, InputMap, AudioSystem …)
   - Kein implizites Ziehen von `graphics.hpp` wenn nur `core.hpp` gebraucht wird.
9. **Konfigurierbar über Daten, nicht über Code-Gabeln.** Szenen, InputMaps, Material-Presets, PostProcess-Ketten als JSON (`src/common/Json.cpp`). Code enthält Defaults, Daten überschreiben — nie `if (game == "foo")`.
10. **YAGNI + DRY:** Keine abstrakten Basen „für später“, keine Template-Metaprogrammierung ohne Messung. Wiederholung nach dem dritten Copy-Paste in eine Funktion — nicht vorher.

### 4.2 API-Schichten

```
Layer 0 — Platform (heute: src/common, src/backend) — stabil
  Window, Monitor, InputState, Joystick, Time, Log, Error
Layer 1 — Graphics/Audio/Assets (heute: src/gl)
  Image, Texture2d/CubeMap, Shader, Material, Model, Font, Sound/Music, Resources
Layer 2 — Engine (neu: src/engine, src/ecs, src/scene)
  Entity, Registry, Scene, System, Transform, Camera, Light, MeshRenderer,
  SpriteRenderer, Animator, PhysicsSystem, InputMap, AudioSystem, FrameGraph
Layer 3 — Game (examples/game, user code)
  AppState oder AppConfig{scene, systems} — nur Layer 2
```

Layer darf nur nach unten abhängen. `src/gl` hängt nie von `src/engine`.

### 4.3 Einheitliche Code-Signaturen (Muster)

**a) Erzeugen — immer `Create` + `expected`:**
```cpp
// Alt (bleibt, Wrapper):
auto w = sgl::Window::Create(hints); // expected<unique_ptr<Window>, Error>

// Neu (Engine):
auto engine = sgl::Engine::Create({.window = {.width=1280,.height=720,.title="Game"}});
if (!engine) { SLOGE("%s", engine.error().message.c_str()); return 1; }

auto scene = engine->createScene("Level1");
auto player = scene->createEntity("Player", "hero");
player.add<Transform>({.position={0,1,0}});
player.add<SpriteRenderer>({.texture = texHandle, .tint = WHITE, .sortingOrder=0});
```

**b) Zugriff — `handle` / `tryGet` / `get` Dreiklang:**
```cpp
if (auto* tr = registry.tryGet<Transform>(e)) tr->position += delta;
auto& tr = registry.get<Transform>(e); // wirft sgl::EcsError wenn fehlt (debug-assert + expected-Overload)
auto h = resources.loadImage("assets/hero.png"); // expected<ResourceHandle<Image>, ResourceError>
if (h) sprite.texture = h->resource; 
```

**c) Systeme — einheitlich `onUpdate`/`onFixedUpdate`/`onRender`:**
```cpp
class MySystem : public sgl::System {
public:
    void onUpdate(Scene& scene, f32 dt) override {
        for (auto [e, tr, vel] : scene.view<Transform, Velocity>()) {
            tr.position += vel.value * dt;
        }
    }
};
engine->scheduler().add<MySystem>();
```

**d) Events — typisiert, kein Stringly-Typed:**
```cpp
engine->events().on<CollisionEnter>([](const CollisionEnter& ev){
    SLOGI("hit %u -> %u", ev.a.id, ev.b.id);
});
engine->events().emit(KeyPressed{Key::Space});
```

**e) Input — Actions statt Tasten:**
```cpp
InputMap map;
map.bind("move", {{Key::A, Key::D}, {Key::W, Key::S}}); // negativ/positiv
map.bind("jump", Key::Space);
map.bind("look", MouseAxis::Delta);

if (map.pressed("jump")) player.get<Rigidbody2d>().jump();
vec2 mv = map.vector2("move"); // x=Axis A/D, y=Axis W/S — normiert, Deadzone in Map
```

**f) Rendering — High-Level gewinnt, Low-Level bleibt:**
```cpp
// High (neu, empfohlen):
// Kein manuelles Batch-Management — RenderSystem sammelt automatisch:
scene.createEntity("Cube").add<MeshRenderer>({.mesh=cubeMesh, .material=mat}).add<Transform>({.position={0,1,0}});
scene.createEntity("Light").add<Light>({.data={.type=LightType::Directional, .direction={-0.4f,-1,-0.3f}}});
// in AppState::onRender nur noch:
engine->render(); // FrameGraph: Shadow → Opaque → Transparent → Post → UI

// Low (bestehend, für Tools/Custom-Pass):
BeginBatch3d(&batch); DrawCube(transform, color); EndBatch3d();
Render3dSettings s; s.camera = cam; BeginRender3d(&batch, s); EndRender3d();
```

**g) Fehler — immer gleich:**
```cpp
auto img = ImageIO::TryLoad("assets/missing.png");
if (!img) { SLOGE("load failed [%d] %s", (int)img.error().code, img.error().message.c_str()); }
// statt: try/catch, statt: bool + out-param, statt: nullptr
```

### 4.4 Konkrete API-Vorschläge je Subsystem

| Subsystem | Heute | Vorschlag (flexible, einheitliche API) | Datei |
|---|---|---|---|
| **Engine-Entry** | `sgl::Init()` + `Window::Create()` + eigene Loop | `Engine::Create(Config)` kapselt `Init`+`Window`+`ResourceManager`+`SceneManager`+`Scheduler`. `Engine::run(Scene&)` treibt Fixed+Variable+Render. `App` bleibt als leichtgewichtigere Alternative | `include/sgl/engine/Engine.hpp` |
| **Window** | 60+ Methoden, freie Funktionen auf `g_actualWindow` | `window.` explizit bevorzugen; freie `GetScreenWidth()` werden Wrapper `[[deprecated("use window.getSize()")]]`. Neu: `Window::Builder` mit Fluent `.size(1280,720).title("x").msaa(4).build()` | `include/sgl/Window.hpp` |
| **Input** | `IsKeyDown()` global, StickyKeys, Callbacks per Window | `InputState` pro Window (1.1) + `InputMap` (4.4). Actions als `std::string` in MVP, später `HashedId`. Deadzone/Curve in `InputBinding` | `include/sgl/engine/InputMap.hpp` |
| **Resources** | `ResourceManager::loadImage(path)` je Typ | Einheitlich: `resources.load<Image>(path/id)` + `resources.get<Image>(id)` + `resources.hotReload()` — templatisiert, statt 7x `loadImage/loadModel`. Alter Code als Overload-Wrapper bleibt | `include/sgl/Resources.hpp` |
| **Material/Shader** | `Shader::FromFile(path)` wirft `ShaderError` | Zusätzlich `Shader::TryFromFile(path) -> expected<Shader, ShaderError>`; `Material::Builder` mit `.albedo(tex).metallic(0.8f).build()` | `include/sgl/Shader.hpp`, `include/sgl/Material.hpp` |
| **2D/3D Draw** | `DrawRectangle()` global in Batch | Bleibt low-level; high-level: Components `SpriteRenderer`, `MeshRenderer`, `Text2d`, `TilemapRenderer`. Batch-Impl bleibt, wird nur von `RenderSystem` gefüttert | `include/sgl/engine/RenderComponents.hpp` |
| **Camera** | `Camera2d`/`Camera3d` separat, `Camera3dController` | Vereinheitlicht: `Camera` Component mit `Projection` Variant (`Ortho`/`Perspective`), `CameraSystem::primary()` wählt Hauptcam. `CameraController` als System statt Vererbung | `include/sgl/engine/CameraSystem.hpp` |
| **Physics** | Header-only `MoveAndSlide`, keine Events | `PhysicsSystem` mit `Rigidbody`+`Collider` Components, `events.on<CollisionEnter>` + `Raycast(scene, Ray3d)` freie Funktion auf Scene. Backend austauschbar (Jolt) | `include/sgl/engine/PhysicsSystem.hpp` |
| **Audio** | `Sound::play()` direkt, `AudioMixer` Bus | `AudioSource` Component `{clip, volume, spatial, loop}` + `AudioSystem` (nutzt `AudioMixer`). 2D/3D über `spatial` + `position` — eine API | `include/sgl/engine/AudioSystem.hpp` |
| **UI** | `Ui2d::button(id, bounds, text)` immediate-mode | Beides: Immediate für Debug (`Ui2d`) + Retained via `UiElement` Components + `UiSystem` (Anchor/Layout) für HUD/Menüs — gleiche Theme/Draw-Calls | `include/sgl/engine/UiSystem.hpp` |
| **Scene/Prefab** | Nur `Tilemap`, kein Scene-Format | `Scene` (+ JSON Serializer), `Prefab::Instantiate(scene, at)` — referenziert Assets per `ResourceId`, kein Absolutpfad im Save | `include/sgl/scene/Scene.hpp` |
| **Events** | Fenster-Callbacks (`setKeyCallback`) | Beides: Callbacks bleiben low-level; high-level: `EventBus` typisiert (`on<T>`, `emit<T>`) auf `Engine` — Input/Key/Collision/Trigger einheitlich | `include/sgl/engine/EventBus.hpp` |
| **Time** | `GetTime()` global | `engine.time().delta()`, `engine.time().fixedDelta()`, `engine.time().total()` — global `GetTime()` wird Wrapper | `include/sgl/engine/Time.hpp` (dünn um `src/common/Time.cpp`) |

### 4.5 Design-Entscheidungen & Nicht-Ziele für die API

- **Kein fluent Builder-Zwang:** Builder nur wo >3 Parameter oder Validierung nötig (Window, RenderSettings, Material). Einfache Structs (`Transform`, `Light3d`) bleiben Aggregate — `Transform{.position={0,1,0}}` ist bereits gut.
- **Kein RTTI/Reflection-Overhead:** Components sind POD-ähnlich; Serialisierung via explizite `toJson`/`fromJson` je Component, kein generisches Reflection-Makro im MVP. `type_index` nur im Registry-Storage.
- **Keine Exceptions in neuer API:** `std::expected` + `SLOGE`; Exceptions nur als Kompat-Wrapper wo heute schon (`ImageIO::Load`).
- **Kein `std::shared_ptr` im User-Code außer Handles:** `ResourceHandle<T>` kapselt es — User hält `Handle`, nie `shared_ptr` direkt.
- **String-IDs in MVP, HashedIds später:** `ResourceId`/`Action`-Namen als `string` lesbar im JSON/Editor; Hashing erst bei Profiling-Engpass.
- **Deprecation statt Bruch:** Jede umgezogene freie Funktion behält 1 Release lang einen `[[deprecated]]`-Wrapper, der an die neue Stelle delegiert. Kein stiller Bruch für `examples/*`.

### 4.6 API-Beispiel: Vollständiges Minimalspiel (Zielbild nach Phase 2–3)

```cpp
#include <sgl/engine.hpp> // core + graphics + engine (oder: <sgl/sgl.hpp>)

int main() {
    auto engine = sgl::Engine::Create({.window={.width=1280,.height=720,.title="Mein Spiel",.msaa=4}});
    if (!engine) return 1;
    auto& resources = engine->resources();

    auto tex = resources.load<sgl::Image>("assets/hero.png").value(); // expected, .value() ok nach Check
    auto shader = sgl::Shader::TryFromFile("assets/pbr.glsl").value();

    sgl::InputMap input;
    input.bind("move", {{sgl::Key::A, sgl::Key::D}, {sgl::Key::W, sgl::Key::S}});
    input.bind("jump", sgl::Key::Space);

    auto scene = engine->createScene("Level1");
    auto player = scene->createEntity("Player", "player");
    player.add<sgl::Transform>({.position={0,1,0}});
    player.add<sgl::SpriteRenderer>({.texture=tex, .tint=sgl::WHITE});
    player.add<sgl::Rigidbody2d>({.motion={.gravityScale=1}});
    player.add<sgl::Collider2d>({.shape={{-16,-16},{16,16}}});

    auto cam = scene->createEntity("Camera");
    cam.add<sgl::Camera>({.is3d=false, .primary=true});
    cam.add<sgl::Transform>({.position={0,0,10}});

    engine->scheduler().add<sgl::PhysicsSystem>();
    engine->scheduler().add<sgl::RenderSystem>();
    engine->on<CollisionEnter>([](const sgl::CollisionEnter& e){ SLOGI("hit"); });

    return engine->run(*scene, {
        .onUpdate = [&](sgl::Scene& s, f32 dt){ 
            vec2 mv = input.vector2("move");
            if (auto* rb = s.tryGet<Rigidbody2d>(player)) rb->motion.velocity.x = mv.x * 200.f;
            if (input.pressed("jump")) { /* ... */ }
        }
    });
}
```

Gleiche Szene lädt alternativ aus Datei — kein Code-Unterschied:

```cpp
auto scene = sgl::Scene::TryLoad("assets/scenes/level1.json", resources).value();
engine->run(*scene);
```

---

## 5. Schritt-für-Schritt Tasks

> Jede Aufgabe: 2–5 Min Fokus. Dateipfade exakt. TDD wo Code entsteht: Test rot → minimal implementieren → grün → commit. Keine vagen Schritte. Jede Aufgabe prüft: *Folgt sie 4.1–4.6?*

### Phase 0 — Bestandsaufnahme & Hygiene (Vereinfachung)

**0.1 Duplikat-Include in `include/sgl/sgl.hpp` entfernen**

- Datei: `C:/Users/cabs/CLionProjects/libSGL/include/sgl/sgl.hpp`
- Befund: Zeile 5 und 31 doppeln `Audio.hpp`.
- Edit: eine der beiden Zeilen entfernen.
- Verify: `cmake --build build 2>&1 | tail -20` — keine Warnung, Tests grün.
- Commit: `chore: remove duplicate include in sgl.hpp`

**0.2 Fehlerkonvention vereinheitlichen (kein Codeumbau, nur Regel)**

- Betroffen: `ImageError` (Exception) vs `Window`/`Model` (`std::expected`). Regel festhalten in `docs/engine/00-conventions.md`:
  - Konstruktion/Laden aus Datei → `std::expected<T, E>`, `TryXxx`-Varianten.
  - Lesezugriffe, die nicht fehlschlagen können → `T&`/`const T&`.
  - Exceptions nur wenn bereits so (ImageIO) — neue APIs nutzen `expected`.
- Verify: Dokument existiert, keine Tests brechen.

**0.3 CMake-Bereinigung**

- Datei: `C:/Users/cabs/CLionProjects/libSGL/CMakeLists.txt`
- Befund: `SGL_SOURCES` listet 38 Dateien manuell. Ab Zeile 52.
- Task: `cmake/sgl_sources.cmake` erzeugen und per `include(cmake/sgl_sources.cmake)` einbinden. Kein Verhalten ändern, nur Liste auslagern. Alternativ `file(GLOB ...)` NICHT verwenden (deterministisch bleiben).
- Verify: `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSGL_BUILD_TESTS=ON 2>&1 | tail -5` → `Configuring done`, `ctest --test-dir build -R sgl_tests --output-on-failure` grün.

**0.4 Clang-Tidy/Format Baseline**

- Dateien: `.clang-tidy`, `.clang-format`
- Task: `cmake --build build --target sgl 2>&1 | grep -i "warning"` bewerten; bestehende Verstöße in `include/sgl/Render3d.hpp` (u.a. `MaterialOverride` public fields) als bewusste Ausnahme in `.clang-tidy` kommentieren, nicht stillschweigend ignorieren.
- Verify: `run-clang-tidy` (oder CI-Schritt) hat 0 neue Findings.

**0.5 Metriken-Snapshot**

- Befehl:
  ```bash
  find include src -type f \( -name '*.hpp' -o -name '*.cpp' -o -name '*.c' \) | xargs wc -l | tail -1
  ctest --test-dir build --output-on-failure 2>&1 | tail -5
  cmake --build build --target sgl 2>&1 | grep -c "error:"
  ```
- Erwartet: Zeilenzahl notieren, Tests grün, 0 Errors. In `docs/engine/00-metrics.md` als Basislinie speichern.

---

### Phase 1 — Fundament vereinfachen & konsolidieren

**1.1 Globales Fenster/Input entkoppeln**

- Dateien: `src/common/Window.cpp` (enthält `g_actualWindow`, `g_inputStats`), `src/common/Input.cpp`, `include/sgl/Input.hpp`, `include/sgl/Window.hpp`
- Problem: `GetMousePosition()` etc. lesen globalen Zustand, `Window` Callbacks schreiben dorthin. Testbarkeit leidet.
- Task: `include/sgl/InputState.hpp` neu — struct `InputState` (Kopie von `g_inputStats`), `Window::getInputState() const` liefert pro-Fenster State. Freie Funktionen `GetMousePosition()` delegieren weiter an `g_actualWindow->getInputState()`, aber markieren als `[[deprecated("use window.getInputState()")]]` für spätere Entfernung. Kein Breaking Change.
- TDD:
  ```cpp
  // tests/test_input_state.cpp
  TEST_CASE("Window InputState is per-window") {
      // zwei Null-Fenster erzeugen (NullBackend), Input simulieren, States vergleichen
  }
  ```
- Verify: `cmake --build build && ctest --test-dir build -R sgl_tests --output-on-failure` grün.
- Commit: `refactor: per-window InputState, legacy globals deprecated`

**1.2 `Batch2d`/`Batch3d` Zugriff vereinheitlichen**

- Dateien: `include/sgl/Render2d.hpp` (Batch2dAccess), `include/sgl/Render3d.hpp`, `src/gl/Render2d.cpp`, `src/gl/Render3d.cpp`
- Task: Gemeinsames Konzept `include/sgl/engine/RenderQueue.hpp` — `template<class Batch> class RenderQueueView` mit `clear()`, `isEmpty()`, `getStats()`. `Batch2dAccess`/`Batch3dAccess` bleiben, erben aber von View. Kein Logikumbau, nur Typ-Hierarchie, damit Systeme generisch gegen Queues programmieren.
- Verify: `tests/test_render3d.cpp` kompiliert unverändert (nur zusätzlich `test_renderqueue.cpp` mit 2 Typ-Checks).

**1.3 Frame-Graph Skelett (ohne Verhalten zu ändern)**

- Neu: `include/sgl/engine/FrameGraph.hpp`, `src/engine/FrameGraph.cpp`
- Inhalt minimal:
  ```cpp
  #pragma once
  #include "sgl/Render2d.hpp"
  #include "sgl/Render3d.hpp"
  namespace sgl::engine {
  class FrameGraph {
  public:
      void beginFrame(const Render3dSettings& s);
      void submit3d(const Batch3d& b);
      void submit2d(const Batch2d& b, const mat3& tr = mat3(1.0f));
      void endFrame();
  };
  }
  ```
  Implementierung ruft zunächst nur `BeginFrame3d`/`SubmitBatch3d`/`EndFrame3d` bzw. `BeginRender2d`/`EndRender2d`. Kein neues GL.
- Test: `tests/test_framegraph.cpp` — ohne GL-Kontext nur Zustandsübergänge (active/inactive).
- Verify: Bauen grün, `ctest` grün.

**1.4 Shader-Hot-Reload vereinheitlichen**

- Dateien: `include/sgl/Shader.hpp` (`Shader::reload()`), `src/common/Resources.cpp` (Shader-Cache hat eigenes Reload), `include/sgl/Resources.hpp`
- Task: `ResourceCache<Shader>::reloadChanged` soll `Shader::reload()` nutzen statt Loader neu aufzurufen. In `src/common/Resources.cpp:reloadChanged()` Zweig für `Shader` spezialisieren.
- Verify: `tests/test_resources.cpp` + `tests/test_shader_texture.cpp` grün.

---

### Phase 2 — ECS & Scene (Herz der Engine)

> Entscheide: **leichtes eigenes ECS** (Sparse-Sets, ~500 LOC) statt EnTT/Flecs-Abhängigkeit — YAGNI, Cache-freundlich, keine fremde ABI. Später austauschbar hinter `Registry`-Interface.

**2.1 Entity / Registry**

- Neu: `include/sgl/ecs/Entity.hpp`, `include/sgl/ecs/Registry.hpp`, `src/ecs/Registry.cpp`
- Spec:
  ```cpp
  // Entity.hpp
  struct Entity { u32 id; u32 gen; bool operator==(const Entity&) const = default; };
  constexpr Entity kNullEntity{0xFFFFFFFFu, 0};
  // Registry.hpp
  class Registry {
  public:
      Entity create();
      void destroy(Entity e);
      bool alive(Entity e) const;
      template<class C, class... Args> C& emplace(Entity e, Args&&...);
      template<class C> C* tryGet(Entity e);
      template<class C> const C* tryGet(Entity e) const;
      template<class C> bool has(Entity e) const;
      template<class C> void remove(Entity e);
      template<class... Cs> auto view(); // range-for mit tuple<Entity, Cs&...>
      size_t aliveCount() const;
  };
  ```
  Intern: `vector<Entity> m_free`, `unordered_map<type_index, unique_ptr<IStorage>>` mit `SparseSetStorage<C>`.
- TDD: `tests/test_ecs.cpp`
  ```cpp
  TEST_CASE("Registry create/destroy reuse") { Registry r; auto a=r.create(); r.destroy(a); auto b=r.create(); REQUIRE(b.id==a.id); REQUIRE(b.gen!=a.gen); }
  TEST_CASE("Registry emplace/has/remove") { Registry r; auto e=r.create(); r.emplace<Position>(e, vec3(1)); REQUIRE(r.has<Position>(e)); r.remove<Position>(e); REQUIRE(!r.has<Position>(e)); }
  TEST_CASE("Registry view") { Registry r; auto e1=r.create(); auto e2=r.create(); r.emplace<Velocity>(e1, vec3(1)); r.emplace<Velocity>(e2, vec3(2)); int n=0; for(auto [en, v]: r.view<Velocity>()) ++n; REQUIRE(n==2); }
  ```
- Verify: `cmake --build build && ctest --test-dir build -R sgl_tests --output-on-failure` grün (neuer Test registriert).

**2.2 Components: Transform + Tag/Name**

- Neu: `include/sgl/ecs/Components.hpp`
- Enthält:
  ```cpp
  struct Name { std::string value; };
  struct Tag { std::string value; };
  struct Transform {
      vec3 position{0}; quat rotation{1,0,0,0}; vec3 scale{1};
      Entity parent{kNullEntity}; std::vector<Entity> children;
      mat4 world{1.0f}; bool dirty{true};
      mat4 localMatrix() const;
  };
  ```
  System `TransformSystem::update(Registry&)` topologisch, berechnet `world = parent.world * localMatrix()` falls dirty. Zyklus-Sicherung per DFS-Visit-Set.
- Test: `tests/test_transform.cpp` — Parent/Child, dirty propagation, cycle.
- Verify: Tests grün.

**2.3 Scene + Prefab**

- Neu: `include/sgl/scene/Scene.hpp`, `src/scene/Scene.cpp`
- Spec:
  ```cpp
  class Scene {
  public:
      Registry registry;
      std::string name;
      Entity createEntity(std::string name="", std::string tag="");
      Entity duplicate(Entity e);
      void destroyEntity(Entity e);
      void clear();
      Entity findByName(std::string_view) const;
      std::vector<Entity> findByTag(std::string_view) const;
      std::expected<void, std::string> loadFromJson(const std::filesystem::path&);
      std::expected<void, std::string> saveToJson(const std::filesystem::path&) const;
  };
  ```
  JSON-Schema vorläufig: `{ "name":"Level1", "entities":[{"id":1,"name":"Player","components":{"Transform":{...},"SpriteRenderer":{...}}}] }`
- Verknüpfung mit `ResourceManager`: Scene ist kein `ResourceCache`-Eintrag, sondern wird über `SceneManager::load(path)` gehandhabt (eigener Cache, weil Scene Registry enthält).
- Test: `tests/test_scene.cpp` — round-trip JSON, find, duplicate.

**2.4 System-Scheduler**

- Neu: `include/sgl/engine/System.hpp`, `src/engine/System.cpp`
- Spec:
  ```cpp
  class System { public: virtual ~System()=default; virtual void onUpdate(Scene&, f32 dt) {} virtual void onFixedUpdate(Scene&, f32 dt) {} virtual void onRender(Scene&, FrameGraph&) {} };
  class SystemScheduler { public: void add(std::unique_ptr<System>); void update(Scene&, f32 dt); void fixedUpdate(Scene&, f32 dt); void render(Scene&, FrameGraph&); };
  ```
  Reihenfolge: `App::onFixedUpdate` ruft `scheduler.fixedUpdate`, `onUpdate` ruft `scheduler.update`, `onRender` füllt FrameGraph und ruft `scheduler.render`.
- Verify: `tests/test_system.cpp` — Reihenfolge, dt-Weitergabe.

**2.5 Integration in `App` (inkrementell, nicht breaking)**

- Datei: `include/sgl/App.hpp` (erweitern um `Scene& getScene()` optional), `src/common/App.cpp`
- Task: `App::Config` erhält `bool useScene{false}`. Wenn true, erzeugt `App` eine `Scene` + `SystemScheduler` und ruft sie im Loop. Bestehende `AppState`-Nutzer unberührt. Beispiel `examples/game/sgl_example_game` migriert als erstes auf Scene.
- Verify: Alle bestehenden Examples starten, `sgl_example_game --frame /tmp/game.png` rendert.

---

### Phase 3 — Rendering als Engine-Modul

**3.1 Render-Components**

- Neu: `include/sgl/engine/RenderComponents.hpp`
  ```cpp
  struct SpriteRenderer { ResourceHandle<Image> image; Color tint{WHITE}; bool visible{true}; int sortingOrder{0}; };
  struct MeshRenderer { std::shared_ptr<Mesh> mesh; std::shared_ptr<Material> material; bool castShadow{true}; bool visible{true}; };
  struct Camera { Camera3d camera3d; Camera2d camera2d; bool is3d{true}; f32 fov{60}, nearClip{0.1f}, farClip{1000}; bool primary{true}; };
  struct Light { Light3d data; };
  ```
- Test: `tests/test_render_components.cpp` — Component-Anlage, Serialize-Roundtrip.

**3.2 RenderSystem (zieht aus Registry in Batches)**

- Neu: `include/sgl/engine/RenderSystem.hpp`, `src/engine/RenderSystem.cpp`
- `RenderSystem::onRender(Scene&, FrameGraph&)`:
  1. Sammelt `MeshRenderer` + `Transform::world` → `Batch3d` (via `DrawMesh` in Batch, nicht direkt GL).
  2. Sammelt `SpriteRenderer` → `Batch2d`.
  3. Baut `Render3dSettings` aus `Camera`+`Light` Components (max 16 Lichter, `kMaxPointShadowLights` beachten).
  4. Pusht in `FrameGraph`.
- Verify: Headless-Render-Test (OSMesa) — `sgl_example_3d_scratch --frame /tmp/scratch.png` Pixel-Check wie bisher, zusätzlich ECS-Pfad rendert identisch.

**3.3 Sortierung & Layering**

- Datei: `src/engine/RenderSystem.cpp`
- 2D: nach `sortingOrder`, dann Y (Top-Down). 3D: opaque front-to-back, transparent back-to-front (Material::isTransparent() via Alpha). `Render3d::Instance::overrideMaterial` für Color-Only wiederverwenden.
- Test: `tests/test_render_sort.cpp` — erwartete Zeichenreihenfolge.

**3.4 Instancing-Optimierung (vereinfacht)**

- Datei: `src/gl/Render3d.cpp` (aktuell `124281` Bytes, ~3156 Zeilen)
- Task: Wenn `Batch3d` N Instanzen desselben `Mesh` enthält, fasse sie zu einem `glDrawElementsInstanced`-Call zusammen (Instanz-Matrix als SSBO/UBO). Fallback: aktueller Pfad. Kein API-Bruch.
- Verify: `GetLastRender3dStats().drawCalls` sinkt bei `DrawCube` x100 von 100 auf ~1 (Test `tests/test_render3d.cpp` erweitern).

**3.5 PostProcess als Graph**

- Dateien: `include/sgl/PostProcess.hpp`, `src/gl/PostProcess.cpp`, `include/sgl/engine/FrameGraph.hpp`
- Task: `PostProcessSettings` wird zu Knoten im FrameGraph (Tonemap, Bloom, Vignette, CRT). `Render3dSettings::usePostProcess` delegiert an Graph. Kein neues Feature, nur Entkopplung.
- Verify: `test_postprocess.cpp` grün, visuelle Tests unverändert.

---

### Phase 4 — Animation, Physik, Audio, Input

**4.1 Skeletal Animation Runtime**

- Dateien: `include/sgl/Model.hpp` (ModelAnimation bereits da), neu `include/sgl/engine/Animator.hpp`, `src/engine/Animator.cpp`
- Component:
  ```cpp
  struct Animator { std::vector<ModelAnimation> clips; int current{0}; f32 time{0}; f32 speed{1}; bool loop{true}; std::vector<mat4> palette; void play(int idx); void update(f32 dt); void apply(Scene& s, Entity root); };
  ```
  `apply` schreibt in `Transform` der Nodes (Translation/Rotation/Scale via `AnimationSampler::getVec3`/`getQuat`). Skinning-Palette für Shader: `palette[i] = world[i] * inverseBind`.
- Test: `tests/test_animator.cpp` — `walk.fbx` Clip auf `zombie.fbx` Skeleton, `palette` nach 0.5s prüfen.
- Verify: `examples/model/sgl_example_model_viewer --frame /tmp/model.png --time 0.5` unverändert, zusätzlich Animator-Beispiel.

**4.2 Tilemap-Physics Brücke**

- Datei: `include/sgl/Tilemap.hpp`, `src/gl/Tilemap.cpp`, `include/sgl/Physics2d.hpp`
- Neu: `src/engine/TilemapCollider.cpp` — Funktion `std::vector<Aabb2d> BuildColliders(const Tilemap&, const std::string& layerName)` — liest Tile-Property `collider=true` (Tiled Custom Property) und Objekt-Layer als AABBs.
- Test: `tests/test_tilemap.cpp` erweitern — Collider-Zahl, AABB-Positionen.

**4.3 PhysicsSystem (2D + 3D)**

- Neu: `include/sgl/engine/PhysicsSystem.hpp`, `src/engine/PhysicsSystem.cpp`
- Components:
  ```cpp
  struct Rigidbody2d { Motion2d motion; bool isKinematic{false}; };
  struct Collider2d { Aabb2d shape; bool isTrigger{false}; };
  struct Rigidbody3d { Motion3d motion; bool isKinematic{false}; };
  struct Collider3d { Aabb3d shape; bool isTrigger{false}; };
  ```
  System: pro fixedUpdate `ApplyGravity` + `MoveAndSlide` gegen `Collider*` der Scene + Events `onCollisionEnter`. Kein externer Solver (Jolt/Box2D optional in Phase 8).
- Test: `tests/test_physics.cpp` — Mauer-Kollision, grounded.

**4.4 Input Actions (Vereinfachung für Spiele)**

- Neu: `include/sgl/engine/InputMap.hpp`, `src/engine/InputMap.cpp`
- Spec:
  ```cpp
  enum class InputActionType { Button, Axis, Vector2d };
  struct InputBinding { Key key; MouseButton mouse; GamepadButton pad; f32 scale{1}; };
  class InputMap { public: void bind(std::string action, InputBinding); bool pressed(std::string_view) const; f32 axis(std::string_view) const; vec2 vector(std::string_view) const; void update(); };
  ```
  Liest aus `Window::getInputState()` (Phase 1.1). Ersetzt verstreute `IsKeyDown`-Checks.
- Test: `tests/test_inputmap.cpp` — simulierter Tastendruck, Action.

**4.5 3D Audio Emitter**

- Dateien: `include/sgl/Audio.hpp`, `src/gl/Audio.cpp`, `include/sgl/AudioMixer.hpp`
- Component: `struct AudioSource { ResourceHandle<Sound> sound; bool loop{false}; f32 volume{1}; vec3 position{0}; bool spatial{false}; };`
  System `AudioSystem` nutzt `ComputeSpatialMix` (schon vorhanden) pro Frame.
- Verify: `examples/audio/*` grün, neues 3D-Beispiel spielt.

---

### Phase 5 — Assets, Serialisierung, Authoring

**5.1 Scene-Serializer (JSON)**

- Neu: `include/sgl/scene/SceneSerializer.hpp`, `src/scene/SceneSerializer.cpp`
- Nutzt `src/common/Json.cpp` (bereits vorhanden, `nlohmann/json`-ähnlich). Serialisiert alle Engine-Components. Deserialisierung nutzt `ResourceManager` für Handles (Pfad → Handle).
- Test: `tests/test_scene_serialize.cpp` — Roundtrip mit Transform+SpriteRenderer+MeshRenderer.

**5.2 Prefab & Variant**

- Neu: `include/sgl/scene/Prefab.hpp`
- `Prefab` ist eine Scene mit einem Root-Entity; `Scene::instantiate(Prefab, Transform)` klont. Pfad-basiert, damit Leveleditor Prefabs referenzieren kann.
- Verify: `tests/test_prefab.cpp`.

**5.3 Leveleditor-Anbindung**

- Ort: `tools/leveleditor/` (Java 25/JavaFX/Weld/Jackson)
- Task: Export `.sgl/scene.json` neben `project.sgl`. Format = `SceneSerializer`-JSON. Import umgekehrt. Tiled `Tilemap` → `Scene` mit Tile-Layern als Entities.
- Steps:
  1. Java: `SceneExporter.java` — schreibt `SceneSerializer`-JSON.
  2. C++: `Tilemap::toScene()` Helper.
- Verify: Demo-Projekt `mvn -q javafx:run -Djavafx.args="--demo"` → Export → `examples/tilemap` lädt die exportierte Scene und rendert ` --frame`.

**5.4 Resource Hot-Reload verbessern**

- Dateien: `src/common/Resources.cpp`, `include/sgl/Resources.hpp`
- Heute: Poll per `reloadChanged()` (Timestamp). Erweiterung: Plattform-Watcher optional (Linux `inotify`, Windows `ReadDirectoryChangesW`, macOS `FSEvents`) hinter Flag `SGL_ENABLE_FILE_WATCHER`. Default bleibt Poll, damit keine neue Abhängigkeit Pflicht ist.
- Verify: `tests/test_resources.cpp` grün, manuell Datei ändern → `reloadChanged()` liefert 1.

**5.5 Asset-Pipeline Docs**

- Neu: `docs/engine/assets.md` — Verzeichnislayout `assets/{images,models,shaders,audio,scenes}`, Manifest-Beispiel, Import-Hinweise für glTF/FBX/OBJ.

---

### Phase 6 — UI, Text, 2D-Features

**6.1 Retained UI-Option (Ergänzung, nicht Ersatz)**

- Datei: `include/sgl/Ui2d.hpp` (aktuell Immediate-Mode, `Ui2d::button`/`checkbox`/`slider`)
- Neu: `include/sgl/engine/UiSystem.hpp` — `UiElement` Component (Rect, Anchor, Layout), `UiSystem` baut aus Entities ein Layout und ruft `Ui2d` zum Zeichnen. Immediate-Mode bleibt für Debug-HUD.
- Verify: `examples/2d/sgl_example_2d_scratch` HUD über ECS.

**6.2 TextLayout ↔ ECS**

- Datei: `include/sgl/TextLayout.hpp`, neu `include/sgl/engine/TextComponent.hpp`
- Component `Text2d { std::string text; f32 size{16}; Color color{WHITE}; TextLayoutOptions opts; }` → RenderSystem zeichnet via `DrawText`.
- Test: `tests/test_textlayout.cpp` grün.

**6.3 Partikel (2D/3D minimal)**

- Neu: `include/sgl/engine/ParticleSystem.hpp`, `src/engine/ParticleSystem.cpp`
- `ParticleEmitter { vec3 position; vec3 velocity; Color start, end; f32 lifetime; u32 maxParticles; enum Shape{Point,Sphere,Box}; }` — CPU-Update, in `Batch2d`/`Batch3d` als quads/cubes. Kein Compute nötig (YAGNI).
- Test: `tests/test_particles.cpp` — Emit, Update, Alive-Count.

**6.4 Sprite-Atlas & Nine-Patch**

- Dateien: `include/sgl/Sprite.hpp`, `src/gl/Sprite.cpp`, `include/sgl/AnimatedSprite.hpp`
- Neu: `include/sgl/engine/Atlas.hpp` — JSON-Atlas (`{ "frames":{"hero": {"x":0,"y":0,"w":32,"h":32}} }`), `Atlas::getSprite(name)`. Nine-Patch `DrawNinePatch(Rectangle, Atlas, margins)`.
- Verify: `tests/test_sprite_atlas.cpp`.

---

### Phase 7 — Optimierung & Vereinfachung (Performance-Härtung)

**7.1 Persistent Mapped Buffers**

- Datei: `src/gl/Render2d.cpp`, `src/gl/Render3d.cpp`
- Heute: pro Frame neue Uploads. Task: Ring-Buffer von 3 PBO/SSBO-Sets mit `glBufferStorage(GL_MAP_PERSISTENT_BIT|...)`. Reduziert Sync-Stalls. Abstrahiert in `src/gl/GlBuffer.hpp`.
- Meas: `GpuTimer` vorher/nachher — `GetLastRender2dStats().gpuTimeMs` bei 10k Sprites.

**7.2 Shader-Cache & Pipeline-Cache**

- Datei: `src/gl/Shader.cpp` (bereits Uniform-Cache), `src/engine/FrameGraph.cpp`
- Task: `ShaderManager` dedupliziert `Shader::FromFile` per `unordered_map<path, weak_ptr<Shader>>`. `GLState` bereits vorhanden — um `PipelineState` (Blend/Depth/Cull) erweitern, Redundanz vermeiden.
- Verify: `test_glstate.cpp` grün, `GetLastRender3dStats().stateChanges` sinkt.

**7.3 Culling-Tuning**

- Datei: `src/gl/Render3d.cpp` (CPU/GPU-Frustumculling + Compute+SSBO)
- Task: Benchmark `Render3dSettings::gpuCulling` vs `cpuCulling` bei 10k Instanzen. Ergebnis in `docs/engine/culling.md`. Default: GPU-Culling bei >1000 Instanzen.
- Cmd:
  ```bash
  ./build/examples/3d/sgl_example_3d_scratch --benchmark 10000 --csv /tmp/cull.csv
  ```

**7.4 Memory & Allocation**

- Dateien: `src/gl/Model.cpp` (lädt alle Meshes in vector), `src/ecs/Registry.cpp`
- Task: `Registry` Storage auf `vector` + `sparse` (EnTT-Style) statt `unordered_map` für Komponenten — Cache-Grind messbar. `Model` Meshes per `std::pmr::monotonic_buffer_resource` laden (ein Arena pro Load).
- Verify: `tests/test_model.cpp` grün, Load-Zeit `loadModel` 10x glTF (z. B. `DamagedHelmet`) vorher/nachher loggen.

**7.5 Vereinfachung: `sgl.hpp` modularisieren**

- Datei: `include/sgl/sgl.hpp` zieht heute 52 Header.
- Task: Aufteilen in `sgl/core.hpp` (Window/Input/Time/Log), `sgl/graphics.hpp` (GL/Shader/Texture/Render), `sgl/engine.hpp` (ECS/Scene/Systems). `sgl.hpp` bleibt als Umbrella, nur Includes umleiten. Damit zahlen kleine Tools nicht für 3D.
- Verify: `examples/window/*` bauen mit `core.hpp` allein.

---

### Phase 8 — Optional / Später (nicht im MVP, aber vorgeplant)

**8.1 Scripting (Lua oder WASM)**

- Neu: `include/sgl/engine/ScriptSystem.hpp` — `Script` Component hält Pfad zu `*.lua` oder `*.wasm`. System ruft `onUpdate` im VM-Sandbox. Kein C++ neu kompilieren für Gameplay. Entscheidung vertagen, aber Interface vorsehen: `System::onUpdate` kann von Script aufgerufen werden.
- Kriterium: YAGNI — erst wenn 2 Spiele ohne Neukompilieren auskommen sollen.

**8.2 Netzwerk (Rollback oder Snapshot)**

- Neu: `include/sgl/engine/NetSystem.hpp` — Snapshot-Interpolation für `Transform` (State-Buffer, `netId`). Kein Physik-Rollback im MVP. Option: `ENet`/`yojimbo` vendorn.

**8.3 Physik-Upgrade (Jolt/Box2D)**

- Heute: `Physics2d/3d` Header-only. Upgrade-Pfad: `PhysicsSystem` bleibt Interface, Backend austauschbar (Strategy). Jolt für 3D, Box2D für 2D als `SGL_PHYSICS_JOLT` Option.

**8.4 Terrain & Vegetation**

- Neu: `include/sgl/engine/Terrain.hpp` — Heightmap → Mesh, LOD, Grass-Instancing. Nutzt `Noise` + `Primitives3d`.

**8.5 Vulkan-Backend (fern)**

- `src/backend/vulkan/` nur wenn OpenGL limitiert. FrameGraph macht Abstraktion leichter, aber nicht vor Phase 7.

---

## 6. Tests / Validation

> Prinzip: TDD — Test zuerst rot, minimal implementieren, grün, commit. Kein Feature ohne Test.

- **Unit:** `tests/test_ecs.cpp`, `test_transform.cpp`, `test_scene.cpp`, `test_system.cpp`, `test_animator.cpp`, `test_physics.cpp` (erweitert), `test_inputmap.cpp`, `test_particles.cpp`, `test_sprite_atlas.cpp`, `test_framegraph.cpp`, `test_render_components.cpp`, `test_scene_serialize.cpp`, `test_prefab.cpp`.
  Befehl je Task:
  ```bash
  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSGL_BUILD_TESTS=ON
  cmake --build build
  ctest --test-dir build -R sgl_tests --output-on-failure
  ctest --test-dir build -R test_ecs --output-on-failure
  ```
  Erwartet: `100% tests passed, 0 tests failed out of N`.

- **Headless-Render:** 
  ```bash
  cmake -S . -B build -G Ninja -DSGL_BUILD_TESTS=ON -DSGL_HEADLESS_RENDER_TESTS=ON -DSGL_BACKEND_OSMESA=ON
  cmake --build build
  ctest --test-dir build -R sgl_render --output-on-failure
  ```
  Erwartet: `sgl_render_font2d`, `sgl_render_font3d`, `sgl_render_model` grün, PNGs unter `build/headless/*.png` vorhanden, visuell wie Referenz.

- **Leveleditor:**
  ```bash
  cd tools/leveleditor && mvn -q test
  mvn -q javafx:run -Djavafx.args="--demo --frame target/editor.png"
  test -f target/editor.png && echo ok
  ```

- **Clang-Tidy/Sanitizer (Linux):**
  ```bash
  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DSGL_SANITIZE="address,undefined" -DSGL_BUILD_TESTS=ON
  cmake --build build && ctest --test-dir build --output-on-failure
  ```

- **Examples als Smoke:**
  ```bash
  ./build/examples/2d/sgl_example_2d_scratch --frame /tmp/2d.png 1280 720
  ./build/examples/3d/sgl_example_3d_scratch --frame /tmp/3d.png
  ./build/examples/game/sgl_example_game --frame /tmp/game.png
  ./build/examples/model/sgl_example_model_viewer --frame /tmp/model.png --time 0.5
  test -f /tmp/2d.png && test -f /tmp/3d.png && echo ok
  ```

---

## 7. Risiken, Tradeoffs, Offene Fragen

| Risiko / Tradeoff | Wirkung | Mitigation |
|---|---|---|
| Eigenes ECS statt EnTT/Flecs | Weniger Features, eigenes Bug-Risiko | Hinter `Registry`-Interface verstecken, jederzeit austauschbar; mit <500 LOC starten |
| Header-only Physics | Kein Solver, keine Joints | Als Prototypen-Physik dokumentieren (`docs/physics.md`), Upgrade-Pfad zu Jolt/Box2D offenlassen |
| `g_actualWindow` globale Eingabe | Thread-unsicher, testschwer | Phase 1.1: per-Window `InputState`, Globals nur noch deprecated Wrapper |
| Shader-Hot-Reload zwei Pfade | Inkonsistenz | Phase 1.4: einheitlich über `Shader::reload()` |
| `sgl.hpp` zieht alles | Lange Build-Zeiten | Phase 7.5: `core.hpp`/`graphics.hpp`/`engine.hpp` Split, `sgl.hpp` bleibt Umbrella |
| OpenGL 4.5 DSA auf macOS 4.1 | `Texture2d`/`Framebuffer` nicht verfügbar | Wie bisher: `VersionUnavailable`, CI baut macOS, Doku `docs/GLFW_PARITY.md` |
| File-Watcher Plattformcode | Mehr Code, Permissions | Optional hinter `SGL_ENABLE_FILE_WATCHER`, Default Poll bleibt |
| FrameGraph zu früh zu komplex | Over-engineering | Phase 1.3 nur Skelett, das bestehende Calls delegiert — kein neues GL vor Phase 3.2 |
| Leveleditor Java↔C++ Formatdrift | Szenen laden nicht | `SceneSerializer` JSON als Single Source of Truth, Export/Import in CI testen |

**Offene Fragen (vor Phase 2 entscheiden):**

1. **Registry Speicher:** `unordered_map<type_index, IStorage>` vs. `tuple`-basiert? Entscheidung: Map — flexibler, Typen zur Laufzeit, kein Recompile bei neuen Components.
2. **Scene-Format:** JSON vs. YAML? JSON — liegt bereits via `src/common/Json.cpp` vor, Leveleditor nutzt Jackson.
3. **Asset-IDs:** String-IDs vs. Hashes? String-IDs (`ResourceId`) behalten, Hashes erst bei messbarem Performance-Engpass.
4. **Threading:** `AsyncResource` nutzt `std::async`; Engine-Systeme single-threaded im MVP. Job-System erst wenn Render/Physics parallel nötig.

---

## 8. Vorschlag für Abarbeitung (Reihenfolge für KI)

1. **Phase 0** komplett (Hygiene) — 1 PR.
2. **Phase 1** (FrameGraph-Skelett, InputState) — 1 PR je Untertask.
3. **Phase 2.1–2.2** (ECS + Transform) — Kern-PR, danach ist Engine arbeitsfähig.
4. **Phase 2.3–2.5** (Scene, Scheduler, App-Integration) — 1 PR.
5. **Phase 3.1–3.3** (RenderSystem) — 1 PR, visuell verifizieren.
6. **Phase 3.4–3.5 + 4.1–4.5** parallelisierbar — je 1 PR.
7. **Phase 5** (Serializer, Prefab, Editor-Anbindung) — 1 PR.
8. **Phase 6–7** (UI/Partikel/Atlas + Optimierung) — iterativ, je 1 PR.

Jeder PR: `cmake --build build && ctest --test-dir build --output-on-failure` grün, kein neues `TODO`/`FIXME`, `.clang-format` eingehalten, `docs/engine/*.md` aktualisiert.

---

## 9. Was NICHT getan wird (YAGNI)

- Kein Vulkan-Backend vor Phase 7.
- Keinvisuelles Scripting (Blueprint) im MVP.
- Kein Netzwerk-Rollback im MVP.
- Kein PBR-IBL vor Forward/Deferred stabil.
- Kein Job-System vor messbarem Bottleneck (GpuTimer zeigt CPU-Wait).

---

*Erzeugt: 2026-11-30 — Basis: README 24k, CMake 425 Zeilen, 52 Public Header, 30 Testsuites, 8 Docs.*
