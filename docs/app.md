# sgl · App / GameState

`App` orchestriert Fenster, Input und Renderaufrufe und trennt die
Spiel-Logik in einen `AppState` mit klarer Lebenszyklus-Semantik. Rendering
selbst bleibt bei `Batch2d`/`Batch3d`, `Render2d`/`Render3d`, `Shader` und
`Framebuffer` – App ist nur die Hauptschleife.

## Minimalbeispiel

```cpp
#include <sgl/sgl.hpp>

class MyState final : public sgl::AppState {
public:
    void onEnter(sgl::App& app) override {
        m_camera.position = {400.0f, 300.0f};
    }

    void onInput(sgl::App& app) override {
        if (sgl::IsKeyPressed(sgl::Key::Escape)) app.requestExit();
    }

    void onRender(sgl::App& app) override {
        const auto framebuffer = app.getWindow().getFramebufferSize();
        const sgl::vec2 size(static_cast<float>(framebuffer.x),
                             static_cast<float>(framebuffer.y));

        sgl::BeginBatch2d(&m_batch);
        sgl::DrawCircle(m_camera.position, 30.0f, sgl::Color{90, 190, 255, 255});
        sgl::EndBatch2d();

        sgl::BeginRender2d(&m_batch, m_camera.viewMatrix(size));
        sgl::EndRender2d();
    }

private:
    sgl::Batch2d m_batch;
    sgl::Camera2d m_camera;
};

int main() {
    sgl::App::Config config;
    config.window.title = "MyGame";
    config.fixedDeltaSeconds = 1.0f / 60.0f;
    config.swapInterval = 1;

    auto app = sgl::App::Create(config);
    if (!app) return 1;

    MyState state;
    app.value()->run(state);
    app->reset();
    sgl::Terminate();
}
```

## Lebenszyklus pro Frame

| Aufruf | Wann |
|---|---|
| `onEnter`      | einmalig vor der Schleife |
| `onInput`      | nach PollEvents, vor Simulation/Rendern |
| `onFixedUpdate`| `fixedDeltaSeconds` Akkumulator; max. pro Frame limitiert |
| `onUpdate`     | variables Delta für Kamera-Logik, UI-Bewegung, … |
| `onRender`     | nach Simulation, vor Swap |
| `onExit`       | einmalig nach der Schleife |

## Fixed-Timestep

- `fixedDeltaSeconds > 0` aktiviert Fixed-Updates.
- `maxFixedStepsPerFrame` begrenzt Catch-up (Simulation bleibt anbindbar).
- Restdelta nach Erreichen des Limits wird gedrosselt, damit kein
  „Lawinen-Effekt“ nach langen Frames entsteht.

`App::requestExit()` beendet die Schleife nach dem aktuellen Schritt.
`GetTime()`/Frame-Timing sind über `app.getTiming()` abfragbar.

## Exit / Fehler

`App::Create()` gibt `std::expected<unique_ptr<App>, Error>` zurück. Nach dem
`run()` ist es sinnvoll, `Terminate()` selbst aufzurufen.
