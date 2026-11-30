#include "sgl/Input.hpp"

#include "sgl/Context.hpp"
#include "sgl/Joystick.hpp"
#include "sgl/Window.hpp"

#include "common/Internal.hpp"

namespace sgl {
namespace {

Window* g_lastInputWindow = nullptr;

std::size_t KeyIndex(const Key key) noexcept {
    const i32 value = static_cast<i32>(key);
    return (value >= 0) ? static_cast<std::size_t>(value) : kInputKeyCount;
}

std::size_t MouseButtonIndex(const MouseButton button) noexcept {
    return static_cast<std::size_t>(button);
}

std::size_t GamepadButtonIndex(const GamepadButton button) noexcept {
    return static_cast<std::size_t>(button);
}

std::size_t GamepadAxisIndex(const GamepadAxis axis) noexcept {
    return static_cast<std::size_t>(axis);
}

}  // namespace

Window*    g_actualWindow = nullptr;
InputState g_inputStats{};

namespace {

// Zustand des fokussierten Fensters; ohne Fenster der globale Fallback, damit
// bestehende Tests und Headless-Code weiter funktionieren.
InputState& ActiveInputState() {
    if (g_actualWindow != nullptr) return g_actualWindow->getInputState();
    return g_inputStats;
}

}  // namespace

std::string GetKeyName(const Key key, const i32 scancode) {
    if (const Window* window = GetCurrentWindow()) {
        return window->getKeyName(key, scancode);
    }
    return {};
}

i32 GetKeyScancode(const Key key) {
    if (const Window* window = GetCurrentWindow()) {
        return window->getKeyScancode(key);
    }
    return -1;
}

bool IsRawMouseMotionSupported() {
    if (const Window* window = GetCurrentWindow()) {
        return window->isRawMouseMotionSupported();
    }
    return false;
}

// ─── Tastatur ────────────────────────────────────────────────────────────────

bool IsKeyDown(const Key key) {
    const InputState& stats = ActiveInputState();
    const std::size_t index = KeyIndex(key);
    return index < stats.keyDown.size() && stats.keyDown[index];
}

bool IsKeyPressed(const Key key) {
    const InputState& stats = ActiveInputState();
    const std::size_t index = KeyIndex(key);
    return index < stats.keyDown.size() && stats.keyDown[index] && !stats.keyPrevious[index];
}

bool IsKeyReleased(const Key key) {
    const InputState& stats = ActiveInputState();
    const std::size_t index = KeyIndex(key);
    return index < stats.keyDown.size() && !stats.keyDown[index] && stats.keyPrevious[index];
}

bool IsKeyUp(const Key key) { return !IsKeyDown(key); }

Key GetKeyPressed() {
    InputState& stats = ActiveInputState();
    if (stats.keyPressedQueueCount == 0) return Key::Unknown;

    const Key key = stats.keyPressedQueue[0];

    --stats.keyPressedQueueCount;
    for (std::size_t i = 0; i < stats.keyPressedQueueCount; ++i) {
        stats.keyPressedQueue[i] = stats.keyPressedQueue[i + 1];
    }

    return key;
}

u32 GetCharPressed() {
    InputState& stats = ActiveInputState();
    if (stats.charPressedQueueCount == 0) return 0;

    const u32 codepoint = stats.charPressedQueue[0];

    --stats.charPressedQueueCount;
    for (std::size_t i = 0; i < stats.charPressedQueueCount; ++i) {
        stats.charPressedQueue[i] = stats.charPressedQueue[i + 1];
    }

    return codepoint;
}

// ─── Maus ────────────────────────────────────────────────────────────────────

bool IsMouseButtonDown(const MouseButton button) {
    const InputState& stats = ActiveInputState();
    const std::size_t index = MouseButtonIndex(button);
    return index < stats.mouseButtonDown.size() && stats.mouseButtonDown[index];
}

bool IsMouseButtonPressed(const MouseButton button) {
    const InputState& stats = ActiveInputState();
    const std::size_t index = MouseButtonIndex(button);
    return index < stats.mouseButtonDown.size() && stats.mouseButtonDown[index] &&
           !stats.mouseButtonPrevious[index];
}

bool IsMouseButtonReleased(const MouseButton button) {
    const InputState& stats = ActiveInputState();
    const std::size_t index = MouseButtonIndex(button);
    return index < stats.mouseButtonDown.size() && !stats.mouseButtonDown[index] &&
           stats.mouseButtonPrevious[index];
}

bool IsMouseButtonUp(const MouseButton button) { return !IsMouseButtonDown(button); }

vec2 GetMousePosition() { return ActiveInputState().mousePosition; }

vec2 GetMouseDelta() {
    const InputState& stats = ActiveInputState();
    return stats.mousePosition - stats.mousePreviousPosition;
}

f32 GetMouseWheelMove() { return ActiveInputState().mouseWheel.y; }

vec2 GetMouseWheelMoveV() { return ActiveInputState().mouseWheel; }

// ─── Gamepads ────────────────────────────────────────────────────────────────

bool IsGamepadAvailable(const i32 gamepad) {
    const InputState& stats = ActiveInputState();
    return gamepad >= 0 && static_cast<std::size_t>(gamepad) < stats.gamepadConnected.size() &&
           stats.gamepadConnected[static_cast<std::size_t>(gamepad)];
}

bool IsGamepadButtonDown(const i32 gamepad, const GamepadButton button) {
    const InputState& stats = ActiveInputState();
    if (gamepad < 0 || static_cast<std::size_t>(gamepad) >= stats.gamepadState.size()) {
        return false;
    }

    const std::size_t index = GamepadButtonIndex(button);
    if (index >= stats.gamepadState[static_cast<std::size_t>(gamepad)].buttons.size()) {
        return false;
    }

    return stats.gamepadState[static_cast<std::size_t>(gamepad)].buttons[index] != 0;
}

bool IsGamepadButtonPressed(const i32 gamepad, const GamepadButton button) {
    const InputState& stats = ActiveInputState();
    if (gamepad < 0 || static_cast<std::size_t>(gamepad) >= stats.gamepadState.size()) {
        return false;
    }

    const std::size_t index = GamepadButtonIndex(button);
    if (index >= stats.gamepadState[static_cast<std::size_t>(gamepad)].buttons.size()) {
        return false;
    }

    const auto slot = static_cast<std::size_t>(gamepad);
    return stats.gamepadState[slot].buttons[index] != 0 &&
           stats.gamepadPreviousState[slot].buttons[index] == 0;
}

bool IsGamepadButtonReleased(const i32 gamepad, const GamepadButton button) {
    const InputState& stats = ActiveInputState();
    if (gamepad < 0 || static_cast<std::size_t>(gamepad) >= stats.gamepadState.size()) {
        return false;
    }

    const std::size_t index = GamepadButtonIndex(button);
    if (index >= stats.gamepadState[static_cast<std::size_t>(gamepad)].buttons.size()) {
        return false;
    }

    const auto slot = static_cast<std::size_t>(gamepad);
    return stats.gamepadState[slot].buttons[index] == 0 &&
           stats.gamepadPreviousState[slot].buttons[index] != 0;
}

bool IsGamepadButtonUp(const i32 gamepad, const GamepadButton button) {
    return !IsGamepadButtonDown(gamepad, button);
}

f32 GetGamepadAxis(const i32 gamepad, const GamepadAxis axis) {
    const InputState& stats = ActiveInputState();
    if (gamepad < 0 || static_cast<std::size_t>(gamepad) >= stats.gamepadState.size()) {
        return 0.0f;
    }

    const std::size_t index = GamepadAxisIndex(axis);
    if (index >= stats.gamepadState[static_cast<std::size_t>(gamepad)].axes.size()) {
        return 0.0f;
    }

    return stats.gamepadState[static_cast<std::size_t>(gamepad)].axes[index];
}

// ─── Frame-Aktualisierung ────────────────────────────────────────────────────

namespace detail {

void BeginInputFrame() {
    InputState& stats = ActiveInputState();

    stats.keyPrevious         = stats.keyDown;
    stats.mouseButtonPrevious = stats.mouseButtonDown;
    stats.mousePreviousPosition = stats.mousePosition;
    stats.gamepadPreviousState  = stats.gamepadState;

    stats.mouseWheel = vec2(0.0f);
    stats.keyPressedQueueCount = 0;
    stats.charPressedQueueCount = 0;
    stats.windowFocused = g_actualWindow != nullptr;
}

void EndInputFrame() {
    InputState& stats = ActiveInputState();

    Window* const window = g_actualWindow;
    const bool    windowChanged = window != g_lastInputWindow;

    if (window != nullptr) {
        if (windowChanged) {
            // Fokuswechsel: Zustand einmalig aus dem Backend synchronisieren.
            for (std::size_t i = 0; i < stats.keyDown.size(); ++i) {
                stats.keyDown[i] = window->isKeyPressed(static_cast<Key>(static_cast<i32>(i)));
            }

            for (std::size_t i = 0; i < stats.mouseButtonDown.size(); ++i) {
                stats.mouseButtonDown[i] =
                    window->isMouseButtonPressed(static_cast<MouseButton>(static_cast<i32>(i)));
            }

            stats.mousePosition = window->getCursorPos();
        }

        stats.modifiers     = window->getModifiers();
        stats.windowFocused = true;
    } else {
        stats.keyDown.fill(false);
        stats.mouseButtonDown.fill(false);
        stats.modifiers     = Modifiers::None;
        stats.windowFocused = false;
    }

    for (std::size_t i = 0; i < stats.gamepadState.size(); ++i) {
        const std::optional<GamepadState> state = GetGamepadState(static_cast<i32>(i));
        stats.gamepadConnected[i] = state.has_value();
        stats.gamepadState[i] = state.value_or(GamepadState{});
    }

    if (windowChanged) {
        // Fokuswechsel: keine Schein-Pressed/Released-Events oder Sprungdeltas.
        stats.keyPrevious           = stats.keyDown;
        stats.mouseButtonPrevious   = stats.mouseButtonDown;
        stats.mousePreviousPosition = stats.mousePosition;
    }

    g_lastInputWindow = window;
}

void ResetInputStats() {
    if (g_actualWindow != nullptr) g_actualWindow->getInputState() = {};
    g_actualWindow    = nullptr;
    g_inputStats      = {};
    g_lastInputWindow = nullptr;
}

void PushKeyPressed(InputState& stats, const i32 key) {
    if (key < 0 || static_cast<std::size_t>(key) >= kInputKeyCount) return;
    if (stats.keyPressedQueueCount >= stats.keyPressedQueue.size()) return;

    stats.keyPressedQueue[stats.keyPressedQueueCount++] = static_cast<Key>(key);
}

void PushCharPressed(InputState& stats, const u32 codepoint) {
    if (stats.charPressedQueueCount >= stats.charPressedQueue.size()) return;

    stats.charPressedQueue[stats.charPressedQueueCount++] = codepoint;
}

void PushKeyPressed(const i32 key) { PushKeyPressed(ActiveInputState(), key); }

void PushCharPressed(const u32 codepoint) { PushCharPressed(ActiveInputState(), codepoint); }

}  // namespace detail
}  // namespace sgl
