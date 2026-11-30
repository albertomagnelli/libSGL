#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · InputMap
//
// Aktionen statt verstreuter Tastenabfragen. Bindings koennen Tasten,
// Maustasten, Gamepad-Buttons und Gamepad-Achsen sein; Achsen/2D-Vektoren
// werden aus Tastenpaaren oder Gamepad-Achsen gebildet.
// ─────────────────────────────────────────────────────────────────────────────

#include <chrono>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "sgl/Input.hpp"
#include "sgl/Types.hpp"

namespace sgl::engine {

struct AxisBinding {
    Key negative{Key::Unknown};
    Key positive{Key::Unknown};

    // Optional statt Tastenpaar: Gamepad-Achse.
    GamepadAxis gamepadAxis{GamepadAxis::Count};
    i32         gamepad{0};
    f32         deadzone{0.15f};
    f32         scale{1.0f};
};

class InputMap {
public:
    void bind(std::string action, Key key);
    void bind(std::string action, MouseButton button);
    void bind(std::string action, GamepadButton button, i32 gamepad = 0);
    void bind(std::string action, AxisBinding axis);
    void bind(std::string action, AxisBinding x, AxisBinding y);

    [[nodiscard]] bool pressed(std::string_view action) const;
    [[nodiscard]] bool down(std::string_view action) const;
    [[nodiscard]] bool released(std::string_view action) const;
    // Einmalig pro Tastendruck; wird beim Loslassen zurueckgesetzt.
    [[nodiscard]] bool pressedOnce(std::string_view action);
    // Sekunden seit dem aktuellen Gedrueckthalten; 0 wenn nicht gedrueckt.
    [[nodiscard]] f32 heldTime(std::string_view action) const;

    [[nodiscard]] f32  axis(std::string_view action) const;
    [[nodiscard]] vec2 vector(std::string_view action) const;

    // Liest den Zustand des aktiven Fensters (bzw. den globalen Fallback).
    [[deprecated("use update(window) oder update(InputState) - Roadmap 1.1")]]
    void update();
    // Explizit pro Fenster; bevorzugt in neuem Code.
    void update(const Window& window);
    // Fuer Tests/Headless: Zustand direkt setzen.
    void update(const InputState& state);

    [[nodiscard]] const InputState& getState() const noexcept { return m_state; }
    void clear() noexcept { m_bindings.clear(); }

private:
    enum class ButtonSource { Key, MouseButton, GamepadButton };

    struct ButtonBinding {
        ButtonSource source{ButtonSource::Key};
        Key          key{Key::Unknown};
        MouseButton  mouse{MouseButton::Left};
        GamepadButton gamepadButton{GamepadButton::A};
        i32           gamepad{0};
    };

    struct VectorBinding {
        AxisBinding x{};
        AxisBinding y{};
    };

    struct ActionBindings {
        std::vector<ButtonBinding> buttons;
        std::vector<AxisBinding>   axes;
        std::vector<VectorBinding> vectors;
    };

    [[nodiscard]] const ActionBindings* find(std::string_view action) const;
    [[nodiscard]] bool  buttonDown(const ButtonBinding& binding) const;
    [[nodiscard]] bool  buttonPreviouslyDown(const ButtonBinding& binding) const;
    [[nodiscard]] f32   axisValue(const AxisBinding& binding) const;

    void refreshActionStates();

    std::unordered_map<std::string, ActionBindings> m_bindings;
    std::unordered_map<std::string, std::chrono::steady_clock::time_point> m_heldSince;
    std::unordered_set<std::string> m_consumed;
    InputState m_state{};
};

}  // namespace sgl::engine
