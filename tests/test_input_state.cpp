#include <catch_amalgamated.hpp>

#include <type_traits>

#include <sgl/Input.hpp>
#include <sgl/InputState.hpp>

using namespace sgl;

// Der alte Name bleibt als Alias erhalten, damit bestehender Code weiterbaut.
static_assert(std::is_same_v<InputState, InputStats>);

namespace {

class InputStateGuard {
public:
    InputStateGuard() : m_stats(g_inputStats), m_window(g_actualWindow) {}
    ~InputStateGuard() {
        g_inputStats   = m_stats;
        g_actualWindow = m_window;
    }

    InputStateGuard(const InputStateGuard&)            = delete;
    InputStateGuard& operator=(const InputStateGuard&) = delete;

private:
    InputState m_stats;
    Window*    m_window;
};

}  // namespace

TEST_CASE("InputState-Instanzen sind unabhaengig", "[input][state]") {
    InputState first;
    InputState second;

    const auto key = static_cast<std::size_t>(Key::W);
    first.keyDown[key]           = true;
    first.mousePosition          = vec2(12.0f, 34.0f);
    first.gamepadConnected[0]    = true;
    first.gamepadState[0].axes[static_cast<std::size_t>(GamepadAxis::LeftX)] = 0.75f;

    REQUIRE_FALSE(second.keyDown[key]);
    REQUIRE(second.mousePosition == vec2(0.0f));
    REQUIRE_FALSE(second.gamepadConnected[0]);
    REQUIRE(second.gamepadState[0].axes[static_cast<std::size_t>(GamepadAxis::LeftX)] == 0.0f);

    // Kopieren liefert einen eigenstaendigen Snapshot (Value-Semantik).
    InputState copy = first;
    copy.keyDown[key] = false;
    REQUIRE(first.keyDown[key]);
}

TEST_CASE("Freie Eingabefunktionen nutzen ohne Fenster den Fallback", "[input][state]") {
    InputStateGuard guard;
    g_actualWindow = nullptr;
    g_inputStats   = {};

    const auto key = static_cast<std::size_t>(Key::Space);
    g_inputStats.keyDown[key] = true;

    REQUIRE(IsKeyDown(Key::Space));
    REQUIRE(IsKeyPressed(Key::Space));

    g_inputStats.mousePosition = vec2(5.0f, 6.0f);
    REQUIRE(GetMousePosition() == vec2(5.0f, 6.0f));
}
