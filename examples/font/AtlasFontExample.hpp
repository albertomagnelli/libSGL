#pragma once

// Gemeinsamer Ablauf für die SDF-/MSDF-Beispiele: Fenster, Batch, Lorem-Ipsum-
// Szene und optionaler Headless-Screenshot. Die Schriftdatei wird über
// Font::Load geladen und kann mit --font überschrieben werden.

#include "FontExampleCommon.hpp"

#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace fontdemo {

using namespace sgl;
using namespace gl;

inline std::filesystem::path ResourcePath(const char* name) {
#ifdef SGL_FONT_EXAMPLE_RESOURCES
    return std::filesystem::path(SGL_FONT_EXAMPLE_RESOURCES) / name;
#else
    return std::filesystem::path(name);
#endif
}

inline constexpr const char* kLoremIpsum2d =
    "Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do\n"
    "eiusmod tempor incididunt ut labore et dolore magna aliqua. Ut enim\n"
    "ad minim veniam, quis nostrud exercitation ullamco laboris nisi ut\n"
    "aliquip ex ea commodo consequat.\n"
    "\n"
    "Duis aute irure dolor in reprehenderit in voluptate velit esse cillum\n"
    "dolore eu fugiat nulla pariatur. Excepteur sint occaecat cupidatat non\n"
    "proident, sunt in culpa qui officia deserunt mollit anim id est laborum.\n"
    "\n"
    "Deutsche Zeichen: äöüß ÄÖÜ - direkt aus dem Latin-1-Bereich.";

inline std::string DescribeFont(const Font& font, const std::string_view mode) {
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), "%s · EM %.0f px · %zu Glyphen · Atlas %dx%d",
                  std::string(mode).c_str(), static_cast<double>(font.getMetrics().size),
                  font.getGlyphs().size(), font.getAtlas().getWidth(),
                  font.getAtlas().getHeight());
    return buffer;
}

inline void BuildAtlasScene(Batch2d& batch, const Font& font, const std::string& heading,
                            const std::string& subtitle) {
    BeginBatch2d(&batch);

    DrawRectangle(Rectangle{32.0f, 28.0f, 1136.0f, 664.0f},
                  Color{18, 22, 32, 255});
    DrawRectangle(Rectangle{32.0f, 28.0f, 1136.0f, 88.0f},
                  Color{30, 38, 54, 255});
    DrawRectangleLines(Rectangle{32.0f, 28.0f, 1136.0f, 664.0f},
                       Color{70, 90, 120, 255}, 2.0f);

    DrawText(font, heading, vec2{56.0f, 44.0f}, 32.0f,
             Color{235, 242, 255, 255});
    DrawText(font, subtitle, vec2{56.0f, 82.0f}, 16.0f,
             Color{150, 170, 200, 255});

    DrawText(font, kLoremIpsum2d, vec2{56.0f, 136.0f}, 22.0f,
             Color{210, 218, 232, 255});

    DrawText(font, "Skalierung: Lorem ipsum", vec2{56.0f, 392.0f}, 52.0f,
             Color{255, 210, 120, 255});
    DrawText(font, "Distanzfelder bleiben beim Vergrößern weich und scharf.",
             vec2{56.0f, 470.0f}, 22.0f, Color{190, 205, 225, 255});
    DrawText(font, "Kleine Größe: Lorem ipsum dolor sit amet, consectetur.",
             vec2{56.0f, 512.0f}, 14.0f, Color{190, 205, 225, 255});

    DrawText(font, "Esc beendet das Beispiel.  --font <datei> lädt eine andere Schrift.",
             vec2{56.0f, 660.0f}, 16.0f, Color{120, 150, 190, 255});

    EndBatch2d();
}

inline void ClearAtlasScreen(const i32 width, const i32 height) {
    glViewport(0, 0, width, height);
    glClearColor(0.04f, 0.05f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

inline bool RenderAtlasFrameToFile(const std::filesystem::path& fontFile,
                                   const std::string& output,
                                   const std::string_view mode,
                                   const i32 width, const i32 height) {
    auto window = CreateWindow(width, height, "sgl · " + std::string(mode) +
                                                 "-Font (headless)",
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

    SetTextPixelSnap(false);
    Batch2d batch;
    BuildAtlasScene(batch, font, std::string(mode) + "-Font aus .sglfont",
                    DescribeFont(font, mode));

    ClearAtlasScreen(width, height);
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

inline int RunAtlasDemo(const int argc, char** argv, const char* program,
                        const std::filesystem::path& defaultFont,
                        const std::string_view mode) {
    std::filesystem::path fontFile = defaultFont;
    std::string framePath;

    for (i32 index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "-h" || argument == "--help") {
            std::printf("%s-Font-Beispiel\n\n"
                        "Aufruf: %s [Optionen]\n\n"
                        "  --font <datei>   .sglfont laden (Default: %s)\n"
                        "  --frame <png>    einen Frame rendern und speichern\n"
                        "  -h, --help       diese Hilfe\n",
                        std::string(mode).c_str(), program,
                        defaultFont.string().c_str());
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
        return 1;
    }

    if (!Initialize()) {
        return 1;
    }

    if (!framePath.empty()) {
        bool ok = false;
        try {
            ok = RenderAtlasFrameToFile(fontFile, framePath, mode, 1200, 720);
        } catch (const std::exception& exception) {
            SLOGE("Frame konnte nicht gerendert werden: %s", exception.what());
        }
        sgl::Terminate();
        return ok ? 0 : 1;
    }

    auto window = CreateWindow(1200, 720, "sgl · " + std::string(mode) +
                                               "-Font (.sglfont)",
                               4, true);
    if (!window) {
        SLOGE("Fenster nicht moeglich. Headless: %s --frame bild.png", program);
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

    SetTextPixelSnap(false);
    Batch2d batch;
    BuildAtlasScene(batch, font, std::string(mode) + "-Font aus .sglfont",
                    DescribeFont(font, mode));

    while (!window->isCloseRequested()) {
        const ivec2 framebuffer = window->getFramebufferSize();
        if (framebuffer.x > 0 && framebuffer.y > 0) {
            ClearAtlasScreen(framebuffer.x, framebuffer.y);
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

}  // namespace fontdemo
