# Metriken-Basislinie

Stand: 2026-11-30

> **Hinweis (2026-12):** Die ECS-/Registry-/Prefab-Metriken sind historisch.
> Aktuell nutzt die Engine flecs v4.2; `include/sgl/ecs` existiert nicht mehr,
> Scene-/Transform-/Prefab-Abschnitte sind überholt.

- Öffentliche Header: `include/sgl/*.hpp` (inkl. `engine`/`scene`; flecs unter
  `third_party/ecs`)
- Renderer: `src/gl/Render2d.cpp`, `src/gl/Render3d.cpp`
- Tests: 254 Testfälle / 9258 Assertions (Release, Stand nach API-Plan)
- Builds: `build-cpp-final`, `build-asan`, `build-werror`, `build-shared`,
  `build-final`
- CI: Linux (X11/Wayland, `-Werror`), Wayland-only, ASan+UBSan,
  clang-tidy (Naming), Windows (WGL), macOS (Cocoa)

Basisbefehle:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DSGL_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

Neue Tasks aktualisieren diese Datei, wenn sie die Zahlen messbar verändern.

## Fortschritt (Arbeitsbaum, ohne Commit)

- Phase 0: 0.1–0.3, 0.5 erledigt; 0.4 (clang-tidy-Ausnahmen) offen.
- Phase 1: 1.1 InputState, 1.2 RenderQueue, 1.3 FrameGraph, 1.4 Shader-Reload.
- Phase 2: 2.1 Registry, 2.2 Transform, 2.3 Scene+JSON, 2.4 SystemScheduler,
  2.5 App-Integration (`Config::useScene`, opt-in).
- Phase 3: 3.1 RenderComponents, 3.2 RenderSystem, 3.3 Sortierung,
  3.4 Instanz-Gruppierung (Draw-Call-Test), 3.5 PostProcess im FrameGraph.
- Phase 4: 4.1 Animator, 4.2 Tilemap-Collider, 4.3 PhysicsSystem (2D/3D),
  4.4 InputMap, 4.5 AudioSystem. 4.2/4.3/4.4/4.5 sind als eigenständige
  Systeme/Module umgesetzt; 4.1 deckt Transform-Posen ab (Skinning-Palette
  bleibt offen).
- Neue Tests: `test_input_state`, `test_renderqueue`, `test_ecs`,
  `test_transform`, `test_scene`, `test_system`, `test_render_components`,
  `test_render_system`, `test_render_sort`, `test_inputmap`,
  `test_audio_system`, `test_physics_system`, `test_tilemap_collider`,
  `test_animator`.
- Phase 5: 5.1 `engine::SceneSerializer` (Transform/Name/Tag, Camera, Light,
  Sprite-/MeshRenderer, Text2d, Physik-, Audio-, Partikel- und UI-Komponenten;
  Asset-Pfade + Resolver), 5.2 Prefab, 5.5 Asset-Dokumentation. 5.3
  (Leveleditor) offen; 5.4 bleibt Poll-basiert.
- Phase 6: 6.1 Retained-UiSystem, 6.2 Text2d, 6.3 ParticleSystem, 6.4 Atlas
  + Nine-Patch.
- Phase 7: 7.1 persistente Ring-Puffer für Render2d und Render3d-Frame-SSBOs
  (`src/gl/GlBuffer.hpp`), 7.2 `ShaderCache` + `PipelineState`, 7.3
  GPU-Culling-Schwellwert + `--benchmark`-Modus + `docs/engine/culling.md`,
  7.4 Registry auf Sparse-Vector und PMR-Arena für `Mesh`-Vertex-/Indexpuffer
  (`ModelArena`; `Model`-Meshliste bleibt `std::vector` für API-Stabilität),
  7.5 Umbrella-Split (`core.hpp`/`graphics.hpp`/`engine.hpp`).
- ASan/UBSan: `build-asan` grün (254 Testfälle / 9276 Assertions).
- Shared-Build: `build-shared` grün (254 Testfälle).


## API-Verbesserungen (2026-11-30, Arbeitsbaum)

- **A:** `App::run()`-Lambdas, `scene.entity(...).add<T>(...)`, Kurzaliase in
  `engine.hpp` (`sgl::Scene`, `sgl::Entity`, `sgl::Transform`, …).
- **B:** `resources.load<T>(path)`, `SpriteRenderer::fromImage`,
  `RenderSystem::getOrCreateTexture`, `Shader::TryFrom*`.
- **C:** `EventBus` inkl. `SceneLoaded`; `PhysicsSystem` emittiert
  `CollisionEnter/Exit` und `TriggerEnter/Exit`.
- **D:** `InputMap::update(Window)`, `pressedOnce`, `heldTime`; `App` hält bei
  `useScene` einen `InputMap`.
- **E:** `FrameGraph::setViewport/getViewport`, `Camera::pixelSpace`,
  `Config::autoRender`; 2D-Defaults dokumentiert.
- **F:** `Rigidbody2d/3d::setVelocity/getVelocity/applyImpulse`,
  `kGravityScreen`/`kGravityWorld`, `docs/engine/physics.md`.
- **G:** `examples/hello/{hello_window,hello_2d,hello_3d,hello_events}.cpp`,
  README-Abschnitt, `docs/engine/quickstart.md` (inkl. EventBus-Abschnitt).
