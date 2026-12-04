#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · InputSystem
//
// Zentrale Input-Fassade fuer die Single-Window-Architektur. Das System liest
// Rohinput nur aus dem globalen Hauptfenster (bzw. einem explizit uebergebenen
// Fenster fuer Tests) und uebersetzt es in einen kleinen ECS-InputState.
//
// Gameplay-Systeme sollen nicht IsKeyDown()/GetMouseDelta() verstreut aufrufen,
// sondern nur diesen InputState lesen.
// ─────────────────────────────────────────────────────────────────────────────

#include <flecs.h>

#include <memory>

#include "sgl/InputState.hpp"
#include "sgl/Types.hpp"
#include "sgl/Window.hpp"
#include "sgl/engine/InputMap.hpp"

namespace sgl::scene {
class Scene;
}

namespace sgl::engine {

// Kleiner, spielnaher Input-Zustand. Er enthaelt keine Fenstertypen, keine
// GL-Objekte und keine rohen Eingabe-Arrays.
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
public:
    InputSystem();
    explicit InputSystem(InputMap& map);

    InputSystem(const InputSystem&) = delete;
    InputSystem& operator=(const InputSystem&) = delete;

    // Bindet Standardaktionen: move, look, fire, primary, quit.
    void bindDefaultActions();

    // Liest das Hauptfenster, wenn window nullptr ist.
    void update(Window* window = nullptr);
    void update(const Window& window);

    // Fuer Tests/Headless: Rohinput direkt setzen.
    void update(const sgl::InputState& rawState);

    // Schreibt zusaetzlich den ECS-Singleton engine::InputState.
    void update(Window* window, flecs::world& world);
    void update(const Window& window, flecs::world& world);
    void update(const sgl::InputState& rawState, flecs::world& world);

    [[nodiscard]] const InputState& state() const noexcept { return m_state; }
    [[nodiscard]] InputMap& map() noexcept { return *m_map; }
    [[nodiscard]] const InputMap& map() const noexcept { return *m_map; }

    // Globale Instanz fuer Beispiele/Systeme ohne eigene InputMap.
    [[nodiscard]] static InputSystem& instance();

    // Registriert ein flecs-System in der Variable-Pipeline (PreUpdate).
    [[nodiscard]] static std::shared_ptr<InputSystem> RegisterInputSystem(
        flecs::world& world, scene::Scene& scene,
        std::shared_ptr<InputSystem> system = nullptr);

private:
    void fillStateFromMap();

    InputMap m_ownedMap;
    InputMap* m_map{&m_ownedMap};
    InputState m_state{};
};

[[nodiscard]] std::shared_ptr<InputSystem> RegisterInputSystem(
    flecs::world& world, scene::Scene& scene,
    std::shared_ptr<InputSystem> system = nullptr);

}  // namespace sgl::engine
