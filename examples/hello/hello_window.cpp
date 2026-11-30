// Minimales Fenster – nur core.hpp, keine Grafik-Schicht.
#include <sgl/core.hpp>

int main() {
    sgl::WindowHints hints;
    hints.title = "Hello Window";
    auto window = sgl::InitWindow(hints);
    if (!window) return 1;

    while (!(*window)->isCloseRequested()) {
        sgl::PollEvents();
        (*window)->swapBuffers();
    }

    window->reset();
    sgl::Terminate();
    return 0;
}
