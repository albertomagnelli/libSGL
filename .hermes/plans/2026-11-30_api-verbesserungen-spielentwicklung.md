# API-Verbesserungen für einfache 2D/3D-Spielentwicklung

Stand: 2026-11-30 — Analyse auf Basis des Arbeitsbaums nach Phase 0–7
(Roadmap `2026-11-30_155802-engine-2d-3d-roadmap.md`). **Nur Plan, nichts umgesetzt.**

Ausgangslage: Build + Tests grün (238 Testfälle), ECS/Scene/Systeme vorhanden.
Die Engine ist funktional, aber ein Einsteiger schreibt für ein laufendes Spiel
noch zu viele Zeilen Boilerplate. Die Punkte unten sind nach Wirkung sortiert.

---

## A — Der „10-Zeilen-Einstieg" (größte Hebelwirkung)

**Zielbild:** Ein spielbares Fenster mit Sprite soll ~10 Zeilen kosten, ohne
Klassen-Ableitung.

### A.1 `App::Create` mit Callback-Lambda-Überladungen
- `App::Create(config)` existiert; `run(AppState&)` zwingt jede Demo zu einer
  `AppState`-Unterklasse (siehe `game_template.cpp`: 162 Zeilen für ein Demo-Spiel).
- Neu: Lambda-Varianten direkt an App:
  ```cpp
  auto app = sgl::App::Create({.window = {...}, .useScene = true});
  app->onUpdate = [](sgl::scene::Scene& s, float dt) { ... };
  app->onRender = [](sgl::scene::Scene& s, sgl::engine::FrameGraph& g) { ... };
  app->run(); // ohne AppState-Objekt
  ```
  Implementierung: dünne `std::function`-Mitglieder, die ein internes
  Adapter-`AppState` aufrufen — kein neuer Loop, `src/common/App.cpp` bleibt.
- Dateien: `include/sgl/App.hpp`, `src/common/App.cpp`, Test in `tests/test_app.cpp`.

### A.2 Entity-Builder (Component-Anlage in einer Zeile)
- Heute: `e = scene->createEntity("Player"); scene->registry.emplace<Transform>(e, ...); scene->registry.emplace<SpriteRenderer>(e, ...);` — dreimal dasselbe `e`.
- Neu: `EntityBuilder` in `include/sgl/scene/Scene.hpp` (oder `ecs/Registry.hpp`):
  ```cpp
  scene->entity("Player")
       .add(engine::TransformLike...) // direkt:
       .add<ecs::Transform>({.position = {0, 1, 0}})
       .add<engine::SpriteRenderer>({.texture = tex})
       .add<engine::Collider2d>({...});
  ```
  Rückgabe `Entity`; `add` gibt `EntityBuilder&` zurück. ~40 Zeilen Header-only.

### A.3 Kurzaliase für die Engine-Schicht
- `sgl::engine::` + `sgl::ecs::` + `sgl::scene::` erzwingen dreifache
  Namensräume pro Datei. In `include/sgl/engine.hpp` zusätzlich:
  ```cpp
  namespace sgl {
      using ecs::Entity; using ecs::Transform; using ecs::Name; using ecs::Tag;
      using scene::Scene;
      // engine-Komponenten bleiben in sgl::engine (Kollisionsgefahr mit Camera2d/3d)
  }
  ```
  Nur Aliase ohne Namenskonflikt; dokumentiert in `docs/engine/00-conventions.md`.

---

## B — Assets: ein Weg, weniger Typen-Chaos

### B.1 Templatisiertes `resources.load<T>(path)` (Roadmap 4.4, nie gebaut)
- `ResourceManager` hat 7× `loadImage/loadModel/loadFont/loadFont2d/loadFont3d/loadSound/loadShader`.
- Neu: eine generische Frontdoor; die bestehenden Methoden bleiben als Wrapper:
  ```cpp
  auto tex = resources.load<Image>("hero.png");   // expected<Handle<Image>, ResourceError>
  auto snd = resources.load<Sound>("jump.ogg");
  ```
  Implementierung: `if constexpr`-Dispatch auf die bestehenden Caches
  (~30 Zeilen in `Resources.hpp` + je eine kleine Map in `Resources.cpp`).
- Offener Punkt: `Font2d`/`Font3d` sind in `Resources.hpp` deklariert, aber es gibt
  kein zentrales `using` — Typquellen prüfen (`Font.hpp`/`MeshFont.hpp`) und sauber
  verdrahten, bevor templatisiert wird.

### B.2 Bild → Textur in einem Zug fürs Rendering
- Aktuelle Kette: `loadImage` → `Texture2d::FromImage` → `make_shared` →
  `SpriteRenderer{.texture = ...}`. Vier Schritte, drei Typen.
- Neu in `include/sgl/engine/RenderComponents.hpp`:
  ```cpp
  struct SpriteRenderer {
      ...
      // Bequemer Weg: teilt sich die Textur-Erzeugung mit RenderSystem-internem Cache.
      static SpriteRenderer fromImage(const Image&, Color tint = WHITE);
  };
  ```
  Plus `RenderSystem`-interne `unordered_map<GLuint/ImageId, shared_ptr<Texture2d>>`,
  damit `loadImage("hero.png")` zweimal dieselbe Textur liefert (heute: pro Aufruf
  eine GPU-Textur — Speicherleck bei viele-Sprites-Szenen).

### B.3 `Shader::TryFromFile` (Roadmap 4.4, fehlt)
- `Shader::FromFile` wirft `ShaderError` — einziger Load-Pfad ohne `expected`
  (widerspricht Konvention 0.2). Neu: `TryFromFile/TryFromFiles/TryFromSource(s)`
  mit `std::expected<Shader, ShaderError>`; `FromFile` wird Wrapper (throw wie heute).
- Dateien: `include/sgl/Shader.hpp`, `src/gl/Shader.cpp`, Test in `test_shader_texture.cpp`.

---

## C — Events: die fehlende Brücke (Roadmap 4.3d, nie gebaut)

### C.1 Minimaler `EventBus`
- `include/sgl/engine/EventBus.hpp` (header-only, ~80 Zeilen):
  ```cpp
  template <class T> void on(std::function<void(const T&)>);
  template <class T> void emit(const T&);   // immediately
  void dispatch();                          // Queue am System-Schrittende leeren
  ```
- Eingebaute Events (POD-Structs im Header): `CollisionEnter/Exit`, `TriggerEnter/Exit`,
  `SceneLoaded`. Kein String-typed Eventsystem (leitplanke 4.1d: typisiert).

### C.2 Physik-Events drahten
- `PhysicsSystem::update2d/3d` zählt Kollisionen nur in `body.collisions`
  (`src/engine/PhysicsSystem.cpp`) — kein Callback, obwohl der Roadmap-Test
  `on<CollisionEnter>` vorsah. Nach Abarbeitung von MoveAndSlide die
  Overlap-Menge (AABB `Overlaps` ist schon header-only vorhanden) mit der
  Vorb frame vergleichen und Enter/Exit auf dem EventBus emitieren.
- `FrameGraph`/Scheduler: `EventBus` an `scene::Scene` hängen
  (`scene->events`), damit Systeme und User-Code dieselbe Instanz nutzen.
- Test: `tests/test_events.cpp` — Boden + fallender Körper → genau 1×
  CollisionEnter, After-Lift 1× Exit.

---

## D — Eingabe: verstreute Rest-Globals aufräumen

### D.1 `InputMap::update(const Window&)`
- `src/engine/InputMap.cpp:211` liest `g_actualWindow` (global!) mit Fallback auf
  `g_inputStats`. Neu: Überladung `update(const Window&)`; die Global-Variante
  bekommt `[[deprecated("use update(window) or update(InputState) — Roadmap 1.1")]]`.
  App mit `useScene` ruft internally `update(window)` auf.
- Damit ist auch Roadmap-Punkt 1.1 („deprecated-Wrapper") nachträglich erfüllt.

### D.2 Action-Zustände ergänzen
- `InputMap` hat `pressed/axis/vector`; für Spiele fehlen die Klassiker:
  `released(action)` (Jump-Cut), `heldTime(action)` (Charge-Angriff),
  `consumed`/`pressedOnce` (Menüs). ~20 Zeilen, Test in `test_inputmap.cpp`.

---

## E — Rendering: Defaults die „einfach" meine

### E.1 2D ohne Handarbeit: `RenderSystem` pickt Viewport automatisch
- `RenderSystem.cpp::ViewportSize()` nutzt `GetScreenWidth/Height` (global).
  Besser: Größe vom `FrameGraph`/Settings (App setzt sie pro Frame) — weniger
  Global, korrekter bei framebuffer≠window (HiDPI).

### E.2 Voreingestellte Kamera-Ortho für 2D-Szenen
- Eine Szene mit nur `Camera{.is3d=false}` soll ohne weitere Settings 2D-Pixel
  == Bildschirm-Pixel liefern. Heute hängt es an `Camera2d::viewMatrix(size)` —
  sicherstellen/ dokumentieren + Regressionstest (headless: `--frame`-PNG mit
  Sprite bei (0,0) liegt oben links).

### E.3 `App`-Flag `autoRender`
- Mit `useScene && !autoRender` muss der Nutzer selbst rendern; Standardfall
  (nur `RenderSystem` im Scheduler) soll „nichts tun müssen" heißen: App ruft
  FrameGraph bereits — OK; dann fehlt nur noch die Doku-Zeile + ein
  20-Zeilen-Beispiel, s. G.1.

---

## F — Physik-Boilerplate halbieren

### F.1 Aggregat-Konfiguration statt Feld-Pingpong
- `Rigidbody2d{.motion = Motion2d{...}}` ist zweistufig; neu: direkte Shorthands
  im struct (`velocity`-Referenz-Methode `setVelocity(vec2)`, `applyImpulse`),
  damit Spielcode `body.setVelocity({200, 0})` schreibt statt Zugriff auf
  `motion.velocity`. Header-only Änderungen in `PhysicsSystem.hpp`.

### F.2 Gravity-Default einheitlich
- `gravity2d = {0, 980}` (Y nach unten, 2D-Schirmkoordinaten) vs.
  `gravity3d = {0, -9.81}` (Y oben) ist korrekt, aber überraschend. Ein
  Doku-Abschnitt + benannte Konstanten `kGravityScreen`, `kGravityWorld`.

---

## G — Beispiele & Doku (wirkt nach außen am meisten)

### G.1 `examples/hello/` — drei Beispiele à < 40 Zeilen
- `hello_window.cpp` (core.hpp allein), `hello_2d.cpp` (Sprite + InputMap),
  `hello_3d.cpp` (Würfel + Licht + Kamera) — jeweils A-API nutzend.
  Diese drei dienen zugleich als Akzeptanztest der Punkte A–D: wenn sie nicht
  < 40 Zeilen brauchen, ist A–D nicht gut genug.

### G.2 README-Abschnitt „Game Engine in 10 Zeilen"
- README ist aktuell GLFW-Positionierung. Oben drunter: ein 2D-Sprite-Codeblock
  (nach A/B/C) + Link auf `docs/engine/quickstart.md` (neu).

### G.3 `docs/engine/00-metrics.md` Fortschrittstabellen-Pflege
- Die offenen Roadmap-Punkte (0.4, 5.3, 5.4, 4.1-Palette, deprecated-Wrapper)
  bleiben sichtbar, damit dieser Plan sie nicht dubliziert, sondern ergänzt.

---

## Vorgeschlagene Reihenfolge

1. **C (EventBus + Physik-Events)** — größte Lücke gegenüber dem verifizierten
   Roadmap-Zielbild, und Spiele brauchen Kollisionsreaktion.
2. **A.2 + A.3** (Builder/Aliase) — reine Header, befreit alle Beispiele.
3. **A.1** (Lambda-App) — macht G.1 möglich.
4. **B.1/B.3** (load<T>, Shader::TryFrom) — Konsistenz-Konvention 0.2.
5. **D** (InputMap ohne Global) — erfüllt Rest von Roadmap 1.1.
6. **A.3/B.2/E/F** — Verfeinerung.
7. **G** — Examples + Doku zum Schluss, als Abnahme der API.

Je Punkt: eigener kleiner Test (Catch2, `tests/CMakeLists.txt`), `ctest`-Green wie
bisher, keine Breaking Changes (Wrapper bleiben stehen), deutsche Kommentare,
nothing committed — Änderungen im Working Tree lassen.
