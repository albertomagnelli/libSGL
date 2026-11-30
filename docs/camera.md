# sgl · Kameras

LibSGL trennt Mathe-Structs von Controllern. `Camera3d`/`Camera2d` sind reine
Datenobjekte; die Controller kapseln typische Spiel-Verhalten.

## Camera2d

`Camera2d` hält Position, Rotation und Zoom und erzeugt die `uTransform`-Matrix
für `Render2d`.

```cpp
sgl::Camera2d camera;
camera.position = vec2(400.0f, 300.0f);
camera.zoom     = 1.5f;

const auto framebuffer = window.getFramebufferSize();
const sgl::vec2 size(static_cast<f32>(framebuffer.x), static_cast<f32>(framebuffer.y));

// Weltkoordinaten -> Bildpixel (Render2d nutzt das im Vertex-Shader).
const sgl::mat3 view = camera.viewMatrix(size);
sgl::BeginRender2d(&batch, view);
sgl::EndRender2d();

// Bildpunkt -> Welt (z. B. Maus auf Weltkoordinate).
const sgl::vec2 mouse  = GetMousePosition();
const sgl::vec2 world  = camera.screenToWorld(mouse, size);
const sgl::vec2 screen = camera.worldToScreen(world, size);
```

**Shake:** `Camera2dController::update(delta)` berechnet den Shake-Offset; die
Weltansicht nutzt `controller.viewMatrix(size)` bzw. `controller.getRenderCamera()`,
damit der Shake sichtbar wird. Das HUD bleibt üblicherweise ohne Shake und
rendert mit `mat3(1.0f)`.

`Camera2dController` ergänzt Follow (exponentielles Nachziehen), Shake und
damping. `update(delta)` bewegt Kamera und Shake-Zustand:

```cpp
sgl::Camera2dController controller;
controller.camera.zoom = 1.5f;
controller.follow(sgl::vec2(200.0f, 300.0f), 0.30f);  // 0 = sofort
controller.addShake(0.4f, 10.0f);

controller.update(delta);

// Weltansicht mit Shake:
const auto framebuffer = window.getFramebufferSize();
const sgl::vec2 size(static_cast<f32>(framebuffer.x), static_cast<f32>(framebuffer.y));
sgl::BeginRender2d(&batch, controller.viewMatrix(size));
sgl::EndRender2d();
```

## Camera3dController

`Camera3dController` schreibt `Camera3d` aus dem globalen sgl-Eingabezustand.

- `Camera3dMode::Orbit` – linke Maustaste + Ziehen dreht um ein Ziel,
  Mausrad zoomt
- `Camera3dMode::FirstPerson` – Mausbewegung dreht, WASD bewegt,
  `upKey/downKey` für Höhe, `fastKey` für Sprint

```cpp
sgl::Camera3dController controller;
controller.mode = sgl::Camera3dMode::Orbit;
controller.target = vec3(0.0f);
controller.distance = 9.0f;
controller.applyOrbit(); // camera.position/target setzen

// pro Frame:
controller.update();

sgl::Render3dSettings settings;
settings.camera = controller.camera;
```

Für Tests ohne Fenster: `orbit()`, `adjustDistance()`, `moveForward()`,
`moveRight()`, `setTarget()` arbeiten auf reinen Feldern und benutzen keine
globalen Eingabefunktionen.

## Konventionen

- `sgl::kPi` ist global definiert (in `Types.hpp`).
- `position` ist der Kamera-/Follow-Punkt; `target` das Blickziel
  (Orbit) bzw. `position + forward` (FirstPerson).
