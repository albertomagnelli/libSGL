#include <catch_amalgamated.hpp>

#include <sgl/Input.hpp>

using namespace sgl;

namespace {

class InputStateGuard {
public:
    InputStateGuard() : m_stats(g_inputStats), m_window(g_actualWindow) {}
    ~InputStateGuard() {
        g_inputStats = m_stats;
        g_actualWindow = m_window;
    }

    InputStateGuard(const InputStateGuard&)            = delete;
    InputStateGuard& operator=(const InputStateGuard&) = delete;

private:
    InputStats m_stats;
    Window*    m_window;
};

}  // namespace

TEST_CASE("InputStats liefert Tastaturzustaende", "[input]") {
    InputStateGuard guard;
    g_inputStats = {};

    const auto a = static_cast<std::size_t>(Key::A);

    g_inputStats.keyDown[a] = true;

    REQUIRE(IsKeyDown(Key::A));
    REQUIRE(IsKeyPressed(Key::A));
    REQUIRE_FALSE(IsKeyReleased(Key::A));
    REQUIRE(IsKeyUp(Key::B));

    g_inputStats.keyPrevious[a] = true;
    REQUIRE_FALSE(IsKeyPressed(Key::A));
    REQUIRE_FALSE(IsKeyReleased(Key::A));

    g_inputStats.keyDown[a] = false;
    REQUIRE(IsKeyReleased(Key::A));
    REQUIRE(IsKeyUp(Key::A));

    REQUIRE_FALSE(IsKeyDown(static_cast<Key>(10000)));
    REQUIRE_FALSE(IsKeyPressed(Key::Unknown));
}

TEST_CASE("InputStats puffert gedrueckte Tasten und Zeichen", "[input]") {
    InputStateGuard guard;
    g_inputStats = {};

    g_inputStats.keyPressedQueue[0] = Key::A;
    g_inputStats.keyPressedQueue[1] = Key::B;
    g_inputStats.keyPressedQueueCount = 2;

    REQUIRE(GetKeyPressed() == Key::A);
    REQUIRE(GetKeyPressed() == Key::B);
    REQUIRE(GetKeyPressed() == Key::Unknown);

    g_inputStats.charPressedQueue[0] = static_cast<u32>('x');
    g_inputStats.charPressedQueue[1] = 0x20ACu;
    g_inputStats.charPressedQueueCount = 2;

    REQUIRE(GetCharPressed() == static_cast<u32>('x'));
    REQUIRE(GetCharPressed() == 0x20ACu);
    REQUIRE(GetCharPressed() == 0u);
}

TEST_CASE("InputStats liefert Mauszustaende", "[input]") {
    InputStateGuard guard;
    g_inputStats = {};

    const auto left = static_cast<std::size_t>(MouseButton::Left);

    g_inputStats.mouseButtonDown[left] = true;

    REQUIRE(IsMouseButtonDown(MouseButton::Left));
    REQUIRE(IsMouseButtonPressed(MouseButton::Left));
    REQUIRE_FALSE(IsMouseButtonReleased(MouseButton::Left));

    g_inputStats.mouseButtonPrevious[left] = true;
    REQUIRE_FALSE(IsMouseButtonPressed(MouseButton::Left));

    g_inputStats.mouseButtonDown[left] = false;
    REQUIRE(IsMouseButtonReleased(MouseButton::Left));
    REQUIRE(IsMouseButtonUp(MouseButton::Left));

    g_inputStats.mousePosition = vec2(10.0f, 20.0f);
    g_inputStats.mousePreviousPosition = vec2(4.0f, 5.0f);
    REQUIRE(GetMouseDelta() == vec2(6.0f, 15.0f));

    g_inputStats.mouseWheel = vec2(0.0f, 2.5f);
    REQUIRE(GetMouseWheelMove() == 2.5f);
    REQUIRE(GetMouseWheelMoveV() == vec2(0.0f, 2.5f));
}

TEST_CASE("InputStats liefert Gamepad-Zustaende", "[input]") {
    InputStateGuard guard;
    g_inputStats = {};

    g_inputStats.gamepadConnected[0] = true;

    const auto a = static_cast<std::size_t>(GamepadButton::A);
    g_inputStats.gamepadState[0].buttons[a] = 1;

    REQUIRE(IsGamepadAvailable(0));
    REQUIRE(IsGamepadButtonDown(0, GamepadButton::A));
    REQUIRE(IsGamepadButtonPressed(0, GamepadButton::A));

    g_inputStats.gamepadPreviousState[0].buttons[a] = 1;
    REQUIRE_FALSE(IsGamepadButtonPressed(0, GamepadButton::A));

    g_inputStats.gamepadState[0].buttons[a] = 0;
    REQUIRE(IsGamepadButtonReleased(0, GamepadButton::A));
    REQUIRE(IsGamepadButtonUp(0, GamepadButton::A));

    REQUIRE_FALSE(IsGamepadAvailable(4));
    REQUIRE_FALSE(IsGamepadButtonDown(99, GamepadButton::A));

    g_inputStats.gamepadState[0].axes[static_cast<std::size_t>(GamepadAxis::LeftX)] = 0.5f;
    REQUIRE(GetGamepadAxis(0, GamepadAxis::LeftX) == 0.5f);
}
