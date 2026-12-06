#include <catch_amalgamated.hpp>

#include <sgl/engine/InputSystem.hpp>
#include <sgl/scene/Scene.hpp>

using namespace sgl;

namespace {

std::size_t KeyIndex(const Key key) {
    return static_cast<std::size_t>(key);
}

sgl::InputState MakeRawState() {
    sgl::InputState state{};
    state.mousePosition = vec2(12.0f, 34.0f);
    state.mousePreviousPosition = vec2(10.0f, 30.0f);
    state.mouseWheel = vec2(0.0f, 1.0f);
    return state;
}

}  // namespace

TEST_CASE("InputSystem uebersetzt Rohinput in einen spielnahen InputState",
          "[engine][inputsystem]") {
    engine::InputSystem input;

    sgl::InputState raw = MakeRawState();
    raw.keyDown[KeyIndex(Key::D)] = true;
    raw.keyDown[KeyIndex(Key::W)] = true;
    raw.keyDown[KeyIndex(Key::Space)] = true;
    raw.mouseButtonDown[static_cast<std::size_t>(MouseButton::Left)] = true;

    input.update(raw);

    CHECK(input.state().move.x == Catch::Approx(1.0f));
    CHECK(input.state().move.y == Catch::Approx(-1.0f));
    CHECK(input.state().fire);
    CHECK(input.state().primaryDown);
    CHECK(input.state().mouse == vec2(12.0f, 34.0f));
    CHECK(input.state().mouseDelta == vec2(2.0f, 4.0f));
    CHECK(input.state().wheel == vec2(0.0f, 1.0f));
}

TEST_CASE("InputSystem liefert quit nur an der Taste-Kante",
          "[engine][inputsystem]") {
    engine::InputSystem input;

    sgl::InputState raw{};
    raw.keyDown[KeyIndex(Key::Escape)] = true;
    raw.keyPrevious[KeyIndex(Key::Escape)] = false;

    input.update(raw);
    CHECK(input.state().quit);

    raw.keyPrevious[KeyIndex(Key::Escape)] = true;
    input.update(raw);
    CHECK_FALSE(input.state().quit);
}

TEST_CASE("InputSystem meldet ein Gamepad auf jedem Slot",
          "[engine][inputsystem][gamepad]") {
    engine::InputSystem input;

    sgl::InputState raw{};
    raw.gamepadConnected[1] = true;
    input.update(raw);
    CHECK(input.state().gamepadConnected);

    raw.gamepadConnected[1] = false;
    input.update(raw);
    CHECK_FALSE(input.state().gamepadConnected);
}

TEST_CASE("InputSystem schreibt den ECS-Singleton InputState",
          "[engine][inputsystem][ecs]") {
    scene::Scene scene("InputSystem");
    engine::InputSystem input;

    sgl::InputState raw{};
    raw.keyDown[KeyIndex(Key::A)] = true;
    raw.keyDown[KeyIndex(Key::S)] = true;

    input.update(raw, scene.world);

    const engine::InputState& state = scene.world.get<engine::InputState>();
    CHECK(state.move.x == Catch::Approx(-1.0f));
    CHECK(state.move.y == Catch::Approx(1.0f));
}
