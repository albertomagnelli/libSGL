// ─────────────────────────────────────────────────────────────────────────────
// mesh_3d_example – lädt eine gebackene Mesh-Schrift (.sglfont) und rendert
// Lorem-Ipsum-Text als extrudierte 3D-Glyphen.
//
// Die Schrift wurde vorab erzeugt mit:
//
//   sgl_fontgen DejaVuSans.ttf -o DejaVuSans-mesh.sglfont
//       --mode mesh --depth 0.1 --quality normal --charset ascii
//
// Zur Laufzeit werden weder TTF noch FreeType benötigt: Die Glyphennetze
// stecken direkt in der Datei. Die Extrusionstiefe ist beim Generieren
// festgeschrieben; DrawText skaliert sie lediglich auf den gewünschten Wert.
//
//   ./sgl_example_meshfont3d_baked
//   ./sgl_example_meshfont3d_baked --font pfad/zur/schrift.sglfont
//   ./sgl_example_meshfont3d_baked --frame bild.png
// ─────────────────────────────────────────────────────────────────────────────

#include "FontExampleCommon.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <cstring>
#include <exception>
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
    std::filesystem::path(SGL_FONT_EXAMPLE_RESOURCES) / "DejaVuSans-mesh.sglfont";

constexpr const char* kLoremMesh =
    "Lorem ipsum dolor sit amet,\n"
    "consectetur adipiscing elit,\n"
    "sed do eiusmod tempor\n"
    "incididunt ut labore et dolore.\n"
    "\n"
    "Duis aute irure dolor in\n"
    "reprehenderit in voluptate velit,\n"
    "excepteur sint occaecat cupidatat.";

constexpr f32 kGlyphSize = 0.16f;  // Welt-Einheiten pro EM
constexpr f32 kGlyphDepth = 0.08f; // Gesamttiefe der Extrusion

struct TextLayout {
    f32 width{0.0f};
    f32 centerY{0.0f};
};

TextLayout ComputeLayout(const Font3d& font) {
    TextLayout layout;
    layout.width = font.measure(kLoremMesh, kGlyphSize);

    const f32 ascent = font.getAscent() * kGlyphSize;
    const f32 descent = font.getDescent() * kGlyphSize;
    const f32 lineHeight = font.getLineHeight() * kGlyphSize;
    const f32 lines = static_cast<f32>(Font3d::LineCount(kLoremMesh));

    const f32 top = ascent;
    const f32 bottom = -(lines - 1.0f) * lineHeight - descent;
    layout.centerY = (top + bottom) * 0.5f;
    return layout;
}

void PrintUsage(const char* program) {
    std::printf(
        "Mesh-Font-Beispiel\n"
        "\n"
        "Aufruf: %s [Optionen]\n"
        "\n"
        "  --font <datei>   .sglfont laden (Default: %s)\n"
        "  --frame <png>    einen Frame rendern und speichern\n"
        "  -h, --help       diese Hilfe\n",
        program, kDefaultFont.string().c_str());
}

Material MakeTextMaterial() {
    Material material;
    material.setAlbedo(Color{240, 245, 255, 255});
    material.setMetallic(0.0f);
    material.setRoughness(0.6f);
    return material;
}

void DrawScene(const Mesh& textMesh, const Material& textMaterial,
               const TextLayout& layout, const i32 width, const i32 height,
               const f32 angle) {
    glViewport(0, 0, width, height);

    const mat4 centered = glm::translate(
        mat4(1.0f), vec3(-layout.width * 0.5f, -layout.centerY, 0.0f));
    const mat4 tilt = glm::rotate(mat4(1.0f), -0.18f, vec3(1.0f, 0.0f, 0.0f));
    const mat4 model = glm::rotate(mat4(1.0f), angle, vec3(0.0f, 1.0f, 0.0f)) *
                       tilt * centered;

    Batch3d batch;
    BeginBatch3d(&batch);
    // Das Text-Mesh wurde einmalig gebaut; pro Frame aendert sich nur die
    // Model-Matrix. DrawText() wuerde die komplette Geometrie jedes Mal neu
    // aus den Glyphen-Meshes zusammensetzen.
    DrawMesh(textMesh, model, textMaterial);
    EndBatch3d();

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 0.15f, 3.2f);
    settings.camera.target = vec3(0.0f, -0.05f, 0.0f);
    settings.camera.fovYDegrees = 42.0f;
    settings.camera.nearPlane = 0.1f;
    settings.camera.farPlane = 50.0f;

    settings.shading = ShadingModel::Phong;
    settings.path = RenderPath::Forward;
    settings.shadows.mode = ShadowMode::None;

    settings.shadowLight.direction = vec3(0.45f, -0.85f, -0.55f);
    settings.shadowLight.color = vec3(0.95f, 0.98f, 1.0f);
    settings.shadowLight.intensity = 3.0f;

    settings.lightCount = 1;
    settings.lights[0].type = LightType::Directional;
    settings.lights[0].direction = vec3(-0.65f, -0.25f, 0.70f);
    settings.lights[0].color = vec3(0.55f, 0.65f, 0.95f);
    settings.lights[0].intensity = 0.6f;

    settings.msaaSamples = SampleCount::Four;
    settings.exposure = 1.0f;
    settings.clearColor = Color{2, 3, 6, 255};
    settings.gpuCulling = false;
    settings.bindlessTextures = true;

    BeginRender3d(&batch, settings);
    EndRender3d();
}

bool RenderFrameToFile(const std::filesystem::path& fontFile,
                       const std::string& output, const i32 width,
                       const i32 height) {
    auto window =
        fontdemo::CreateWindow(width, height, "sgl · Mesh-Font (headless)",
                               0, false);
    if (!window) {
        SLOGE("Kein OpenGL-Kontext fuer den Headless-Modus verfuegbar.");
        return false;
    }

    const Font3d font = Font3d::FromFile(fontFile);
    if (!font.isValid()) {
        SLOGE("Schrift ist ungueltig: %s", fontFile.string().c_str());
        return false;
    }

    const TextLayout layout = ComputeLayout(font);
    const Mesh textMesh = BuildTextMesh(font, kLoremMesh, kGlyphSize, kGlyphDepth);
    const Material textMaterial = MakeTextMaterial();
    DrawScene(textMesh, textMaterial, layout, width, height, 0.76f);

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
            ok = RenderFrameToFile(fontFile, framePath, 1100, 760);
        } catch (const std::exception& exception) {
            SLOGE("Frame konnte nicht gerendert werden: %s", exception.what());
        }
        sgl::Terminate();
        return ok ? 0 : 1;
    }

    auto window = fontdemo::CreateWindow(1100, 760, "sgl · Mesh-Font (.sglfont)",
                                         4, true);
    if (!window) {
        SLOGE("Fenster nicht moeglich. Headless: %s --frame bild.png", argv[0]);
        sgl::Terminate();
        return 1;
    }

    Font3d font;
    try {
        font = Font3d::FromFile(fontFile);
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

    const TextLayout layout = ComputeLayout(font);
    const Mesh textMesh = BuildTextMesh(font, kLoremMesh, kGlyphSize, kGlyphDepth);
    const Material textMaterial = MakeTextMaterial();
    const f64 start = GetTime();

    while (!window->isCloseRequested()) {
        const ivec2 framebuffer = window->getFramebufferSize();
        //if (framebuffer.x > 0 && framebuffer.y > 0) {
            const f32 angle = static_cast<f32>((GetTime() - start) * 0.25);
            DrawScene(textMesh, textMaterial, layout, framebuffer.x, framebuffer.y,angle);
            window->swapBuffers();
        //}

        if (IsKeyDown(Key::Escape)) {
            window->setCloseRequested(true);
        }
        PollEvents();
    }

    window.reset();
    sgl::Terminate();
    return 0;
}
