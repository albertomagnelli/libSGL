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
InputStats g_inputStats{};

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
    const std::size_t index = KeyIndex(key);
    return index < g_inputStats.keyDown.size() && g_inputStats.keyDown[index];
}

bool IsKeyPressed(const Key key) {
    const std::size_t index = KeyIndex(key);
    return index < g_inputStats.keyDown.size() && g_inputStats.keyDown[index] &&
           !g_inputStats.keyPrevious[index];
}

bool IsKeyReleased(const Key key) {
    const std::size_t index = KeyIndex(key);
    return index < g_inputStats.keyDown.size() && !g_inputStats.keyDown[index] &&
           g_inputStats.keyPrevious[index];
}

bool IsKeyUp(const Key key) { return !IsKeyDown(key); }

Key GetKeyPressed() {
    if (g_inputStats.keyPressedQueueCount == 0) return Key::Unknown;

    const Key key = g_inputStats.keyPressedQueue[0];

    --g_inputStats.keyPressedQueueCount;
    for (std::size_t i = 0; i < g_inputStats.keyPressedQueueCount; ++i) {
        g_inputStats.keyPressedQueue[i] = g_inputStats.keyPressedQueue[i + 1];
    }

    return key;
}

u32 GetCharPressed() {
    if (g_inputStats.charPressedQueueCount == 0) return 0;

    const u32 codepoint = g_inputStats.charPressedQueue[0];

    --g_inputStats.charPressedQueueCount;
    for (std::size_t i = 0; i < g_inputStats.charPressedQueueCount; ++i) {
        g_inputStats.charPressedQueue[i] = g_inputStats.charPressedQueue[i + 1];
    }

    return codepoint;
}

// ─── Maus ────────────────────────────────────────────────────────────────────

bool IsMouseButtonDown(const MouseButton button) {
    const std::size_t index = MouseButtonIndex(button);
    return index < g_inputStats.mouseButtonDown.size() && g_inputStats.mouseButtonDown[index];
}

bool IsMouseButtonPressed(const MouseButton button) {
    const std::size_t index = MouseButtonIndex(button);
    return index < g_inputStats.mouseButtonDown.size() && g_inputStats.mouseButtonDown[index] &&
           !g_inputStats.mouseButtonPrevious[index];
}

bool IsMouseButtonReleased(const MouseButton button) {
    const std::size_t index = MouseButtonIndex(button);
    return index < g_inputStats.mouseButtonDown.size() && !g_inputStats.mouseButtonDown[index] &&
           g_inputStats.mouseButtonPrevious[index];
}

bool IsMouseButtonUp(const MouseButton button) { return !IsMouseButtonDown(button); }

vec2 GetMousePosition() { return g_inputStats.mousePosition; }

vec2 GetMouseDelta() { return g_inputStats.mousePosition - g_inputStats.mousePreviousPosition; }

f32 GetMouseWheelMove() { return g_inputStats.mouseWheel.y; }

vec2 GetMouseWheelMoveV() { return g_inputStats.mouseWheel; }

// ─── Gamepads ────────────────────────────────────────────────────────────────

bool IsGamepadAvailable(const i32 gamepad) {
    return gamepad >= 0 && static_cast<std::size_t>(gamepad) < g_inputStats.gamepadConnected.size() &&
           g_inputStats.gamepadConnected[static_cast<std::size_t>(gamepad)];
}

bool IsGamepadButtonDown(const i32 gamepad, const GamepadButton button) {
    if (gamepad < 0 || static_cast<std::size_t>(gamepad) >= g_inputStats.gamepadState.size()) {
        return false;
    }

    const std::size_t index = GamepadButtonIndex(button);
    if (index >= g_inputStats.gamepadState[static_cast<std::size_t>(gamepad)].buttons.size()) {
        return false;
    }

    return g_inputStats.gamepadState[static_cast<std::size_t>(gamepad)].buttons[index] != 0;
}

bool IsGamepadButtonPressed(const i32 gamepad, const GamepadButton button) {
    if (gamepad < 0 || static_cast<std::size_t>(gamepad) >= g_inputStats.gamepadState.size()) {
        return false;
    }

    const std::size_t index = GamepadButtonIndex(button);
    if (index >= g_inputStats.gamepadState[static_cast<std::size_t>(gamepad)].buttons.size()) {
        return false;
    }

    const auto slot = static_cast<std::size_t>(gamepad);
    return g_inputStats.gamepadState[slot].buttons[index] != 0 &&
           g_inputStats.gamepadPreviousState[slot].buttons[index] == 0;
}

bool IsGamepadButtonReleased(const i32 gamepad, const GamepadButton button) {
    if (gamepad < 0 || static_cast<std::size_t>(gamepad) >= g_inputStats.gamepadState.size()) {
        return false;
    }

    const std::size_t index = GamepadButtonIndex(button);
    if (index >= g_inputStats.gamepadState[static_cast<std::size_t>(gamepad)].buttons.size()) {
        return false;
    }

    const auto slot = static_cast<std::size_t>(gamepad);
    return g_inputStats.gamepadState[slot].buttons[index] == 0 &&
           g_inputStats.gamepadPreviousState[slot].buttons[index] != 0;
}

bool IsGamepadButtonUp(const i32 gamepad, const GamepadButton button) {
    return !IsGamepadButtonDown(gamepad, button);
}

f32 GetGamepadAxis(const i32 gamepad, const GamepadAxis axis) {
    if (gamepad < 0 || static_cast<std::size_t>(gamepad) >= g_inputStats.gamepadState.size()) {
        return 0.0f;
    }

    const std::size_t index = GamepadAxisIndex(axis);
    if (index >= g_inputStats.gamepadState[static_cast<std::size_t>(gamepad)].axes.size()) {
        return 0.0f;
    }

    return g_inputStats.gamepadState[static_cast<std::size_t>(gamepad)].axes[index];
}

// ─── Frame-Aktualisierung ────────────────────────────────────────────────────

namespace detail {

void BeginInputFrame() {
    InputStats& stats = g_inputStats;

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
    InputStats& stats = g_inputStats;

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
    g_actualWindow   = nullptr;
    g_inputStats     = {};
    g_lastInputWindow = nullptr;
}

void PushKeyPressed(const i32 key) {
    if (key < 0 || static_cast<std::size_t>(key) >= kInputKeyCount) return;
    if (g_inputStats.keyPressedQueueCount >= g_inputStats.keyPressedQueue.size()) return;

    g_inputStats.keyPressedQueue[g_inputStats.keyPressedQueueCount++] = static_cast<Key>(key);
}

void PushCharPressed(const u32 codepoint) {
    if (g_inputStats.charPressedQueueCount >= g_inputStats.charPressedQueue.size()) return;

    g_inputStats.charPressedQueue[g_inputStats.charPressedQueueCount++] = codepoint;
}

}  // namespace detail
}  // namespace sgl
