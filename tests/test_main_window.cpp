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

    // CreateMainWindow ist idempotent: die Single-Window-Architektur laedt kein
    // zweites Fenster nach.
    auto again = CreateMainWindow(hints);
    REQUIRE(again);
    REQUIRE(*again == window);

    DestroyMainWindow();
    CHECK_FALSE(HasMainWindow());
    CHECK(GetMainWindow() == nullptr);
}
