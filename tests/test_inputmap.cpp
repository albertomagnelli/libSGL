#include <catch_amalgamated.hpp>

#include <chrono>
#include <thread>

#include <sgl/engine/InputMap.hpp>

using namespace sgl;
using namespace sgl::engine;

namespace {

constexpr std::size_t KeyIndex(const Key key) {
    return static_cast<std::size_t>(key);
}

constexpr std::size_t GamepadButtonIndex(const GamepadButton button) {
    return static_cast<std::size_t>(button);
}

constexpr std::size_t GamepadAxisIndex(const GamepadAxis axis) {
    return static_cast<std::size_t>(axis);
}

}  // namespace

TEST_CASE("InputMap bindet Tasten und liefert Kanten", "[engine][inputmap]") {
    InputMap map;
    map.bind("jump", Key::Space);

    InputState state;
    state.keyDown[KeyIndex(Key::Space)]     = true;
    state.keyPrevious[KeyIndex(Key::Space)] = false;

    map.update(state);
    REQUIRE(map.pressed("jump"));
    REQUIRE(map.down("jump"));
    REQUIRE_FALSE(map.released("jump"));

    state.keyPrevious[KeyIndex(Key::Space)] = true;
    map.update(state);
    REQUIRE_FALSE(map.pressed("jump"));
    REQUIRE(map.down("jump"));

    state.keyDown[KeyIndex(Key::Space)] = false;
    map.update(state);
    REQUIRE(map.released("jump"));
    REQUIRE_FALSE(map.down("jump"));

    REQUIRE_FALSE(map.pressed("unknown"));
    REQUIRE(map.axis("unknown") == 0.0f);
    REQUIRE(map.vector("unknown") == vec2(0.0f));
}

TEST_CASE("InputMap bildet Achsen und Vektoren aus Tastenpaaren", "[engine][inputmap]") {
    InputMap map;
    map.bind("move_x", AxisBinding{Key::A, Key::D});
    map.bind("move", AxisBinding{Key::A, Key::D}, AxisBinding{Key::W, Key::S});

    InputState state;
    state.keyDown[KeyIndex(Key::D)] = true;

    map.update(state);
    REQUIRE(map.axis("move_x") == 1.0f);
    REQUIRE(map.vector("move") == vec2(1.0f, 0.0f));

    state.keyDown[KeyIndex(Key::W)] = true;
    map.update(state);
    REQUIRE(map.vector("move") == vec2(1.0f, -1.0f));

    state.keyDown[KeyIndex(Key::A)] = true;
    map.update(state);
    REQUIRE(map.axis("move_x") == 0.0f);
    REQUIRE(map.vector("move") == vec2(0.0f, -1.0f));
}

TEST_CASE("InputMap unterstuetzt Maus und Gamepad", "[engine][inputmap]") {
    InputMap map;
    map.bind("fire", MouseButton::Left);
    map.bind("jump", GamepadButton::A, 1);

    InputState state;
    state.mouseButtonDown[0]     = true;
    state.mouseButtonPrevious[0] = false;

    state.gamepadState[1].buttons[GamepadButtonIndex(GamepadButton::A)] = 1;
    state.gamepadPreviousState[1].buttons[GamepadButtonIndex(GamepadButton::A)] = 0;

    map.update(state);
    REQUIRE(map.pressed("fire"));
    REQUIRE(map.pressed("jump"));

    state.mouseButtonDown[0] = false;
    state.mouseButtonPrevious[0] = true;
    map.update(state);
    REQUIRE(map.released("fire"));
}

TEST_CASE("InputMap liest Gamepad-Achsen mit Deadzone", "[engine][inputmap]") {
    InputMap map;

    AxisBinding stick;
    stick.gamepadAxis = GamepadAxis::LeftX;
    stick.gamepad = 0;
    stick.deadzone = 0.2f;
    map.bind("stick", stick);

    InputState state;
    state.gamepadState[0].axes[GamepadAxisIndex(GamepadAxis::LeftX)] = 0.1f;
    map.update(state);
    REQUIRE(map.axis("stick") == 0.0f);

    state.gamepadState[0].axes[GamepadAxisIndex(GamepadAxis::LeftX)] = 0.5f;
    map.update(state);
    REQUIRE(map.axis("stick") == Catch::Approx(0.5f));
    REQUIRE(map.down("stick"));
}

TEST_CASE("InputMap update() liest ohne Fenster den globalen Fallback", "[engine][inputmap]") {
    const InputState savedState = g_inputStats;
    Window* const savedWindow = g_actualWindow;

    g_actualWindow = nullptr;
    g_inputStats = {};
    g_inputStats.keyDown[KeyIndex(Key::E)] = true;

    InputMap map;
    map.bind("interact", Key::E);
    map.update(g_inputStats);
    REQUIRE(map.pressed("interact"));

    g_inputStats = savedState;
    g_actualWindow = savedWindow;
}

TEST_CASE("InputMap bietet released, pressedOnce und heldTime", "[engine][inputmap]") {
    InputMap map;
    map.bind("jump", Key::Space);

    InputState state;
    state.keyDown[KeyIndex(Key::Space)] = true;
    state.keyPrevious[KeyIndex(Key::Space)] = false;
    map.update(state);

    REQUIRE(map.pressedOnce("jump"));
    REQUIRE_FALSE(map.pressedOnce("jump"));

    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    REQUIRE(map.heldTime("jump") > 0.0f);

    state.keyPrevious[KeyIndex(Key::Space)] = true;
    map.update(state);
    REQUIRE_FALSE(map.pressed("jump"));
    REQUIRE(map.down("jump"));

    state.keyDown[KeyIndex(Key::Space)] = false;
    map.update(state);
    REQUIRE(map.released("jump"));
    REQUIRE(map.heldTime("jump") == 0.0f);

    state.keyDown[KeyIndex(Key::Space)] = true;
    state.keyPrevious[KeyIndex(Key::Space)] = false;
    map.update(state);
    REQUIRE(map.pressedOnce("jump"));
}
