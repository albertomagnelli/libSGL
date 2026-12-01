# Quickstart

## Fenster

```cpp
#include <sgl/core.hpp>

int main() {
    sgl::WindowHints hints;
    hints.title = "Hallo";
    auto window = sgl::InitWindow(hints);
    if (!window) return 1;
    while (!(*window)->isCloseRequested()) {
        sgl::PollEvents();
        (*window)->swapBuffers();
    }
    window->reset();
    sgl::Terminate();
}
```

## 2D mit App-Lambdas

```cpp
#include <sgl/engine.hpp>

int main() {
    sgl::App::Config config;
    config.window.width = 800;
    config.window.height = 600;
    config.window.title = "2D";
    config.useScene = true;

    auto app = sgl::App::Create(config);
    if (!app) return 1;
    app.value()->onRender = [](sgl::Scene&, sgl::engine::FrameGraph& graph) {
        sgl::BeginBatch2d();
        sgl::DrawRectangle({300, 250, 200, 120}, sgl::WHITE);
        sgl::EndBatch2d();
        graph.submit2d(sgl::GetDefaultBatch2d());
    };
    app.value()->run();
}
```

`autoRender` ist standardmäßig `true`: App beginnt den FrameGraph vor
`onRender` und beendet ihn nach der flecs-Render-Pipeline. Mit
`autoRender = false` steuerst du `beginFrame()`/`endFrame()` selbst.

## Entities und Komponenten

```cpp
auto& scene = *app.value()->getScene();
const sgl::Entity player = scene.world.entity("Player");
player.set<sgl::Transform>(sgl::Transform{.position = {0, 1, 0}});
player.set<sgl::engine::SpriteRenderer>(
    sgl::engine::SpriteRenderer::fromImage(image));
player.set<sgl::engine::Rigidbody2d>();
player.set<sgl::scene::Tag>(sgl::scene::Tag{"player"});
```

`scene.world` ist die flecs-Welt; Komponenten werden mit `set/ensure/get_mut`
gelesen und geschrieben. `scene.createEntity(...)` setzt Name/Tag und die
Scene-Marker-Komponente.

## 3D

```cpp
sgl::Camera3d camera3d;
camera3d.position = {0, 2, 6};
sgl::engine::Camera camera;
camera.camera3d = camera3d;
const sgl::Entity cameraEntity = scene.world.entity("Camera");
cameraEntity.set<sgl::engine::Camera>(camera);
cameraEntity.set<sgl::Transform>(sgl::Transform{});

sgl::engine::Light sun;
sun.data.type = sgl::LightType::Directional;
scene.world.entity("Sun").set<sgl::engine::Light>(sun);

sgl::engine::RegisterRenderSystem(scene.world, scene,
                                 *app.value()->getFrameGraph());
```

Ein `Batch3d` mit `DrawCube`/`DrawMesh` wird im `onRender`-Callback per
`graph.submit3d(batch)` eingereicht; `RenderSystem` baut Kamera/Lichter aus den
Components.

## Events und Physik

```cpp
scene.events.on<sgl::CollisionEnter>([&](const sgl::CollisionEnter& event) {
    // event.a / event.b
});

sgl::engine::RegisterPhysicsSystem(scene.world, scene);
```

`PhysicsSystem` emittiert `CollisionEnter/Exit` und `TriggerEnter/Exit`.
Eigene Events: `scene.events.on<MyEvent>(...)` + `scene.events.emit(...)`.

## Input

```cpp
sgl::engine::InputMap input;
input.bind("jump", sgl::Key::Space);
input.bind("move", sgl::engine::AxisBinding{sgl::Key::A, sgl::Key::D},
                    sgl::engine::AxisBinding{sgl::Key::W, sgl::Key::S});

app.value()->onUpdate = [&](sgl::Scene&, f32) {
    input.update(app.value()->getWindow());
    if (input.pressedOnce("jump")) { /* ... */ }
};
```

`pressedOnce`, `heldTime` und `released` ergänzen `pressed`/`axis`/`vector`.

## Assets

```cpp
sgl::ResourceManager resources;
auto image = resources.load<sgl::Image>("assets/hero.png");
auto sound = resources.load<sgl::Sound>("assets/jump.wav");
```

`load<T>` ist die gemeinsame Frontdoor; die typisierten `loadImage`,
`loadModel`, … bleiben als Wrapper bestehen.

## EventBus

`scene.events` ist eine typisierte Event-Bus-Instanz; Handler werden pro Typ
registriert. `emit` ruft sofort auf, `post` legt in die Queue, `dispatch`
stellt sie am Ende des Systemschritts zu.

```cpp
struct ScoreEvent { int points; };

scene.events.on<ScoreEvent>([](const ScoreEvent& event) {
    std::printf("Score +%d\n", event.points);
});

scene.events.on<sgl::CollisionEnter>([&](const sgl::CollisionEnter& event) {
    // Kollisionsreaktion; event.a und event.b sind Entities.
    scene.events.post(ScoreEvent{10});
});

sgl::engine::RegisterPhysicsSystem(scene.world, scene);
app.value()->onUpdate = [&](sgl::Scene& s, float) { s.events.dispatch(); };
```

Vollständiges Beispiel: `examples/hello/hello_events.cpp`.
