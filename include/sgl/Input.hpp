#pragma once

#include <array>
#include <cstddef>
#include <string>

#include "InputState.hpp"
#include "Types.hpp"

namespace sgl {

// Kompatibilitaetsname fuer bestehenden Code.
using InputStats = InputState;

// Fenster, das aktuell den Eingabefokus hat (nicht zu verwechseln mit dem
// aktuellen OpenGL-Kontext, siehe GetCurrentWindow()).
extern Window*    g_actualWindow;
extern InputState g_inputStats;

// ─── Abfragen auf dem aktiven Fenster ────────────────────────────────────────
//
// Diese freien Funktionen bleiben als duenne Wrapper erhalten. Neuer Code
// nutzt window.getInputState() direkt.

[[nodiscard]] bool IsKeyDown(Key key);
[[nodiscard]] bool IsKeyPressed(Key key);  // diese Frame gedrueckt
[[nodiscard]] bool IsKeyReleased(Key key); // diese Frame losgelassen
[[nodiscard]] bool IsKeyUp(Key key);

// Naechste gedrueckte Taste bzw. naechstes Zeichen aus der Event-Queue.
[[nodiscard]] Key GetKeyPressed();
[[nodiscard]] u32 GetCharPressed();

[[nodiscard]] bool IsMouseButtonDown(MouseButton button);
[[nodiscard]] bool IsMouseButtonPressed(MouseButton button);
[[nodiscard]] bool IsMouseButtonReleased(MouseButton button);
[[nodiscard]] bool IsMouseButtonUp(MouseButton button);
[[nodiscard]] vec2 GetMousePosition();
[[nodiscard]] vec2 GetMouseDelta();
[[nodiscard]] f32  GetMouseWheelMove();
[[nodiscard]] vec2 GetMouseWheelMoveV();

[[nodiscard]] bool IsGamepadAvailable(i32 gamepad);
[[nodiscard]] bool IsGamepadButtonDown(i32 gamepad, GamepadButton button);
[[nodiscard]] bool IsGamepadButtonPressed(i32 gamepad, GamepadButton button);
[[nodiscard]] bool IsGamepadButtonReleased(i32 gamepad, GamepadButton button);
[[nodiscard]] bool IsGamepadButtonUp(i32 gamepad, GamepadButton button);
[[nodiscard]] f32  GetGamepadAxis(i32 gamepad, GamepadAxis axis);

} // namespace sgl
