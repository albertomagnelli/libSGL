// ─────────────────────────────────────────────────────────────────────────────
// bitmap_2d_example – lädt eine gebackene Bitmap-Schrift (.sglfont) und
// schreibt Lorem-Ipsum-Text damit auf den Bildschirm.
//
// Die Schrift wurde vorab erzeugt mit:
//
//   sgl_fontgen DejaVuSans.ttf -o DejaVuSans-15.sglfont
//       --mode bitmap --size 15 --family "DejaVu Sans"
//
// Sie enthält den ASCII-Bereich und Latin-1 (191 Glyphen) als eingebettetes
// Graustufen-PNG; die Datei braucht zur Laufzeit keine TTF mehr.
//
//   ./sgl_example_bitmapfont2d
//   ./sgl_example_bitmapfont2d --font pfad/zur/schrift.sglfont
//   ./sgl_example_bitmapfont2d --frame bild.png
// ─────────────────────────────────────────────────────────────────────────────

#include "FontExampleCommon.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

using namespace sgl;
using namespace gl;

namespace {

#ifndef SGL_FONT_EXAMPLE_RESOURCES
#define SGL_FONT_EXAMPLE_RESOURCES "."
#endif

const std::filesystem::path kDefaultFont =
    std::filesystem::path(SGL_FONT_EXAMPLE_RESOURCES) / "DejaVuSans-15.sglfont";

constexpr const char* kLoremIpsum =
    "Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do\n"
    "eiusmod tempor incididunt ut labore et dolore magna aliqua. Ut enim\n"
    "ad minim veniam, quis nostrud exercitation ullamco laboris nisi ut\n"
    "aliquip ex ea commodo consequat.\n"
    "\n"
    "Duis aute irure dolor in reprehenderit in voluptate velit esse cillum\n"
    "dolore eu fugiat nulla pariatur. Excepteur sint occaecat cupidatat non\n"
    "proident, sunt in culpa qui officia deserunt mollit anim id est laborum.\n"
    "\n"
    "Deutsche Zeichen: äöüß ÄÖÜ ß- direkt aus dem Latin-1-Bereich.";

void PrintUsage(const char* program) {
    std::printf(
        "Bitmap-Schrift-Beispiel\n"
        "\n"
        "Aufruf: %s [Optionen]\n"
        "\n"
        "  --font <datei>   .sglfont laden (Default: %s)\n"
        "  --frame <png>    einen Frame rendern und speichern\n"
        "  -h, --help       diese Hilfe\n",
        program, kDefaultFont.string().c_str());
}

void BuildScene(Batch2d& batch, const Font& font) {
    BeginBatch2d(&batch);

    DrawRectangle(Rectangle{32.0f, 28.0f, 936.0f, 544.0f},
                  Color{18, 22, 32, 255});
    DrawRectangle(Rectangle{32.0f, 28.0f, 936.0f, 64.0f},
                  Color{30, 38, 54, 255});
    DrawRectangleLines(Rectangle{32.0f, 28.0f, 936.0f, 544.0f},
                       Color{70, 90, 120, 255}, 2.0f);

    DrawText(font, "Bitmap-Font aus .sglfont", vec2{56.0f, 46.0f}, 24.0f,
             Color{235, 242, 255, 255});
    DrawText(font, "15 px · eingebettetes PNG · 191 Glyphen (ASCII + Latin-1)",
             vec2{56.0f, 72.0f}, 15.0f, Color{150, 170, 200, 255});

    DrawText(font, kLoremIpsum, vec2{56.0f, 120.0f}, 15.0f,
             Color{210, 218, 232, 255});

    DrawText(font, "Esc beendet das Beispiel.", vec2{56.0f, 536.0f}, 15.0f,
             Color{120, 150, 190, 255});

    EndBatch2d();
}

void ClearScreen(const i32 width, const i32 height) {
    glViewport(0, 0, width, height);
    glClearColor(0.04f, 0.05f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

bool RenderFrameToFile(const std::filesystem::path& fontFile,
                       const std::string& output, const i32 width,
                       const i32 height) {
    auto window =
        fontdemo::CreateWindow(width, height, "sgl · Bitmap-Font (headless)",
                               0, false);
    if (!window) {
        SLOGE("Kein OpenGL-Kontext fuer den Headless-Modus verfuegbar.");
        return false;
    }

    const Font font = Font::Load(fontFile);
    if (!font.isValid()) {
        SLOGE("Schrift ist ungueltig: %s", fontFile.string().c_str());
        return false;
    }

    SetTextPixelSnap(true);
    Batch2d batch;
    BuildScene(batch, font);

    ClearScreen(width, height);
    BeginRender2d(&batch);
    EndRender2d();

    std::vector<u8> pixels(static_cast<std::size_t>(width) * height * 4);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    Image image(width, height, ImageFormat::Rgba);
    std::memcpy(image.getData(), pixels.data(), pixels.size());
    image.flipVertically();
    ImageIO::Save(image, output);
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    std::filesystem::path fontFile = kDefaultFont;
    std::string framePath;

    for (i32 index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "-h" || argument == "--help") {
            PrintUsage(argv[0]);
            return 0;
        }
        if (argument == "--font" && index + 1 < argc) {
            fontFile = argv[++index];
            continue;
        }
        if (argument == "--frame" && index + 1 < argc) {
            framePath = argv[++index];
            continue;
        }
        std::fprintf(stderr, "Unbekanntes Argument: %s\n\n", argument.c_str());
        PrintUsage(argv[0]);
        return 1;
    }

    if (!fontdemo::Initialize()) {
        return 1;
    }

    if (!framePath.empty()) {
        bool ok = false;
        try {
            ok = RenderFrameToFile(fontFile, framePath, 1000, 600);
        } catch (const std::exception& exception) {
            SLOGE("Frame konnte nicht gerendert werden: %s", exception.what());
        }
        sgl::Terminate();
        return ok ? 0 : 1;
    }

    auto window =
        fontdemo::CreateWindow(1000, 600, "sgl · Bitmap-Font (.sglfont)", 4, true);
    if (!window) {
        SLOGE("Fenster nicht moeglich. Headless: %s --frame bild.png", argv[0]);
        sgl::Terminate();
        return 1;
    }

    Font font;
    try {
        font = Font::Load(fontFile);
    } catch (const std::exception& exception) {
        SLOGE("Schrift konnte nicht geladen werden: %s", exception.what());
        SLOGE("Mit --font <datei> eine andere .sglfont angeben.");
        window.reset();
        sgl::Terminate();
        return 1;
    }
    if (!font.isValid()) {
        SLOGE("Schrift ist ungueltig: %s", fontFile.string().c_str());
        window.reset();
        sgl::Terminate();
        return 1;
    }

    // Bitmap-Atlanten sind fuer ihre native Groesse gedacht; Pixel-Snapping
    // haelt die Glyphen bei 15 px gestochen scharf.
    SetTextPixelSnap(true);

    Batch2d batch;
    BuildScene(batch, font);

    while (!window->isCloseRequested()) {
        const ivec2 framebuffer = window->getFramebufferSize();
        if (framebuffer.x > 0 && framebuffer.y > 0) {
            ClearScreen(framebuffer.x, framebuffer.y);
            BeginRender2d(&batch);
            EndRender2d();
            window->swapBuffers();
        }

        if (IsKeyDown(Key::Escape)) {
            window->setCloseRequested(true);
        }
        PollEvents();
    }

    window.reset();
    sgl::Terminate();
    return 0;
}
