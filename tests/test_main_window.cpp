#include <catch_amalgamated.hpp>

#include <sgl/Window.hpp>

using namespace sgl;

TEST_CASE("Single-Window-API haelt genau ein Hauptfenster", "[window][mainwindow]") {
    DestroyMainWindow();

    WindowHints hints;
    hints.width = 64;
    hints.height = 64;
    hints.title = "sgl main window test";
    hints.visible = false;
    hints.clientApi = ClientApi::OpenGL;
    hints.contextVersionMajor = 3;
    hints.contextVersionMinor = 3;
    hints.contextProfile = ContextProfile::Core;
    hints.samples = 0;

    auto created = CreateMainWindow(hints);
    if (!created) {
        WARN("Kein Hauptfenster erstellbar: " << created.error().message);
        return;
    }

    Window* window = *created;
    REQUIRE(window != nullptr);
    REQUIRE(HasMainWindow());
    REQUIRE(GetMainWindow() == window);

    // Standard-Schliesstaste ist Escape und loest das Close-Event aus.
    i32 closeEvents = 0;
    window->setCloseCallback([&closeEvents] { ++closeEvents; });

    REQUIRE(window->getCloseKey() == Key::Escape);
    window->onKey(Key::Escape, 0, KeyAction::Press, Modifiers::None);
    REQUIRE(window->isCloseRequested());
    REQUIRE(closeEvents == 1);

    // Key::Unknown deaktiviert das automatische Schliessen.
    window->setCloseRequested(false);
    closeEvents = 0;
    SetCloseKey(Key::Unknown);
    window->onKey(Key::Escape, 0, KeyAction::Press, Modifiers::None);
    REQUIRE_FALSE(window->isCloseRequested());
    REQUIRE(closeEvents == 0);

    // Nur ein einzelner Tastendruck schliesst; Repeat und andere Tasten nicht.
    SetCloseKey(Key::Escape);
    window->onKey(Key::Escape, 0, KeyAction::Repeat, Modifiers::None);
    REQUIRE_FALSE(window->isCloseRequested());
    REQUIRE(closeEvents == 0);

    window->onKey(Key::Space, 0, KeyAction::Press, Modifiers::None);
    REQUIRE_FALSE(window->isCloseRequested());
    REQUIRE(closeEvents == 0);

    SetCloseKey(Key::Unknown);

    // CreateMainWindow ist idempotent: die Single-Window-Architektur laedt kein
    // zweites Fenster nach.
    auto again = CreateMainWindow(hints);
    REQUIRE(again);
    REQUIRE(*again == window);

    DestroyMainWindow();
    CHECK_FALSE(HasMainWindow());
    CHECK(GetMainWindow() == nullptr);
}
