#include <catch_amalgamated.hpp>

#include <sgl/Window.hpp>

using namespace sgl;

TEST_CASE("Freie Fensterfunktionen ohne aktuelles Fenster", "[window]") {
    REQUIRE_FALSE(IsWindowReady());
    REQUIRE_FALSE(WindowShouldClose());
    REQUIRE_FALSE(IsWindowFocused());
    REQUIRE_FALSE(IsWindowMinimized());
    REQUIRE_FALSE(IsWindowMaximized());
    REQUIRE_FALSE(IsWindowHidden());
    REQUIRE_FALSE(IsWindowHovered());
    REQUIRE_FALSE(IsWindowFullscreen());

    REQUIRE(GetScreenWidth() == 0);
    REQUIRE(GetScreenHeight() == 0);
    REQUIRE(GetRenderWidth() == 0);
    REQUIRE(GetRenderHeight() == 0);
    REQUIRE(GetWindowPosition() == ivec2(0));
    REQUIRE(GetWindowScaleDPI() == vec2(1.0f));
    REQUIRE(GetWindowHandle().window == nullptr);
    REQUIRE(GetClipboardText().empty());

    // Setter muessen ohne Fenster gefahrlos ignoriert werden.
    SetWindowTitle("ohne Fenster");
    SetWindowPosition(ivec2(10, 20));
    SetWindowSize(ivec2(320, 200));
    SetWindowOpacity(0.5f);
    SetWindowMinSize(ivec2(100, 100));
    SetWindowMaxSize(ivec2(800, 600));
    SetWindowSizeLimits(ivec2(100, 100), ivec2(800, 600));
    SetWindowMonitor(0);
    ShowWindow();
    HideWindow();
    SwapBuffers();
    SetWindowFocused();
    MinimizeWindow();
    MaximizeWindow();
    RestoreWindow();
    RequestWindowAttention();
    ToggleFullscreen();
    SetClipboardText("test");
    SetWindowShouldClose(true);
    CloseWindow();
    SetCloseKey(Key::Escape);
    SetCloseKey(Key::Unknown);
}
