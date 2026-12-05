#include <catch_amalgamated.hpp>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#include <sgl/Framebuffer.hpp>
#include <sgl/GL.hpp>
#include <sgl/Image.hpp>
#include <sgl/Render3d.hpp>
#include <sgl/ShaderBackground.hpp>
#include <sgl/Window.hpp>
#include <sgl/engine/FrameGraph.hpp>

using namespace sgl;

namespace {

struct ShaderBackgroundTestContext {
    ShaderBackgroundTestContext() {
        if (auto result = Init(); !result) {
            return;
        }

        WindowHints hints;
        hints.width = 96;
        hints.height = 96;
        hints.title = "sgl shader background test";
        hints.visible = false;
        hints.contextVersionMajor = 4;
        hints.contextVersionMinor = 6;
        hints.contextProfile = ContextProfile::Core;

        auto window = Window::Create(hints);
        if (!window) {
            Terminate();
            return;
        }

        this->window = std::move(*window);
        this->window->makeContextCurrent();
        gl::Load();
    }

    ~ShaderBackgroundTestContext() {
        window.reset();
        Terminate();
    }

    std::unique_ptr<Window> window;
};

bool HasTestContext(const ShaderBackgroundTestContext& context) {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }
    return true;
}

f32 Luminance(const std::array<u8, 4>& pixel) {
    return static_cast<f32>(pixel[0]) + static_cast<f32>(pixel[1]) +
           static_cast<f32>(pixel[2]);
}

}  // namespace

TEST_CASE("ShaderBackground-Standardwerte", "[shaderbackground]") {
    ShaderBackground background;

    REQUIRE_FALSE(background.isValid());
    REQUIRE(background.isHdrOutput());
    REQUIRE(background.getLastError().empty());
    REQUIRE_FALSE(background.shader().isValid());

    // Ohne Shader gibt es nichts neu zu laden.
    REQUIRE_FALSE(background.reload());
    REQUIRE_FALSE(background.getLastError().empty());
}

TEST_CASE("ShaderBackground lehnt ungueltigen Quelltext ab", "[gl][shaderbackground]") {
    ShaderBackgroundTestContext context;
    if (!HasTestContext(context)) {
        return;
    }

    ShaderBackground background;
    REQUIRE_FALSE(background.createFromSource("void main() { das ist kein GLSL }"));
    REQUIRE_FALSE(background.isValid());
    REQUIRE_FALSE(background.getLastError().empty());
}

TEST_CASE("ShaderBackground setzt vUv, uResolution, uTime und uFrame",
          "[gl][shaderbackground]") {
    ShaderBackgroundTestContext context;
    if (!HasTestContext(context)) {
        return;
    }

    constexpr const char* source = R"(
#version 460 core
in vec2 vUv;
out vec4 fragColor;

uniform vec2 uResolution;
uniform float uTime;
uniform int uFrame;

void main() {
    const float resolutionOk =
        (uResolution.x > 0.0 && uResolution.y > 0.0) ? 1.0 : 0.0;
    fragColor = vec4(vUv.x, uTime, float(uFrame) / 10.0, resolutionOk);
}
)";

    ShaderBackground background;
    REQUIRE(background.createFromSource(source));
    REQUIRE(background.isValid());

    constexpr i32 size = 64;
    FramebufferOptions options;
    options.isDepth = false;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    target.bind();
    target.setViewport();
    background.setHdrOutput(false);
    background.draw(size, size, 0.25f, 7u);
    Framebuffer::BindDefault();

    const Image image = target.readPixels();
    const std::array<u8, 4> bottomLeft = image.getPixel(2, 2);
    const std::array<u8, 4> bottomRight = image.getPixel(size - 3, 2);
    const std::array<u8, 4> center = image.getPixel(size / 2, size / 2);

    INFO("unten links: " << static_cast<int>(bottomLeft[0]) << ", "
                         << static_cast<int>(bottomLeft[1]));
    INFO("unten rechts: " << static_cast<int>(bottomRight[0]));
    INFO("Mitte: " << static_cast<int>(center[1]) << ", " << static_cast<int>(center[2]));

    // vUv hat den Ursprung unten links: rechts ist rot, oben ist gruen.
    REQUIRE(bottomLeft[0] < 40);
    REQUIRE(bottomRight[0] > 200);
    // uTime = 0.25 -> ungefähr 64, uFrame = 7 -> ungefähr 179.
    REQUIRE(center[1] > 50);
    REQUIRE(center[1] < 80);
    REQUIRE(center[2] > 160);
    REQUIRE(center[2] < 195);
    // uResolution wurde gesetzt (Alpha = 1).
    REQUIRE(center[3] > 200);
}

TEST_CASE("ShaderBackground rendert als Render3d-Hintergrund", "[gl][shaderbackground]") {
    ShaderBackgroundTestContext context;
    if (!HasTestContext(context)) {
        return;
    }

    constexpr const char* source = R"(
#version 460 core
in vec2 vUv;
out vec4 fragColor;

void main() {
    fragColor = vec4(0.15, 0.45, 0.85, 1.0);
}
)";

    ShaderBackground background;
    REQUIRE(background.createFromSource(source));
    background.setHdrOutput(true);

    constexpr i32 size = 64;
    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    Render3dSettings settings;
    settings.clearColor = Color{0, 0, 0, 255};
    settings.shadows.mode = ShadowMode::None;
    settings.pointShadows.enabled = false;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;
    settings.path = RenderPath::Forward;
    settings.exposure = 1.0f;
    settings.shaderBackground = &background;

    target.bind();
    target.setViewport();
    BeginFrame3d(settings);
    EndFrame3d();
    Framebuffer::BindDefault();

    const Image image = target.readPixels();
    const std::array<u8, 4> center = image.getPixel(size / 2, size / 2);

    INFO("Mitte: " << static_cast<int>(center[0]) << ", " << static_cast<int>(center[1])
                   << ", " << static_cast<int>(center[2]));
    REQUIRE(Luminance(center) > 30.0f);
    REQUIRE(center[2] > center[0]);
}

TEST_CASE("FrameGraph behaelt den ShaderBackground bei setSettings",
          "[gl][shaderbackground]") {
    ShaderBackgroundTestContext context;
    if (!HasTestContext(context)) {
        return;
    }

    constexpr const char* source = R"(
#version 460 core
in vec2 vUv;
out vec4 fragColor;

void main() {
    fragColor = vec4(0.85, 0.10, 0.55, 1.0);
}
)";

    ShaderBackground background;
    REQUIRE(background.createFromSource(source));
    background.setHdrOutput(true);

    constexpr i32 size = 64;
    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    engine::FrameGraph graph;
    graph.setShaderBackground(&background);

    target.bind();
    target.setViewport();
    graph.beginFrame(Render3dSettings{});

    // Der RenderSystem reicht seine eigenen Settings ein; der zuvor gesetzte
    // Hintergrund darf dabei nicht verloren gehen.
    Render3dSettings systemSettings;
    systemSettings.clearColor = Color{0, 0, 0, 255};
    graph.setSettings(systemSettings);

    graph.endFrame();
    Framebuffer::BindDefault();

    const Image image = target.readPixels();
    const std::array<u8, 4> center = image.getPixel(size / 2, size / 2);

    INFO("Mitte: " << static_cast<int>(center[0]) << ", " << static_cast<int>(center[1])
                   << ", " << static_cast<int>(center[2]));
    REQUIRE(center[0] > 20);
    REQUIRE(center[2] > 20);
}

TEST_CASE("ShaderBackground behaelt beim fehlerhaften Reload die alte Fassung",
          "[gl][shaderbackground]") {
    ShaderBackgroundTestContext context;
    if (!HasTestContext(context)) {
        return;
    }

    const std::filesystem::path path =
        std::filesystem::temp_directory_path() / "sgl_shader_background_reload_test.frag";

    {
        std::ofstream file(path);
        file << "#version 460 core\n"
                "in vec2 vUv;\n"
                "out vec4 fragColor;\n"
                "void main() { fragColor = vec4(0.20, 0.75, 0.30, 1.0); }\n";
    }

    ShaderBackground background;
    REQUIRE(background.createFromFile(path));
    REQUIRE(background.isValid());

    {
        std::ofstream file(path);
        file << "// absichtlich kaputt\nvoid main() { kein glsl }\n";
    }

    REQUIRE_FALSE(background.reload());
    REQUIRE(background.isValid());
    REQUIRE_FALSE(background.getLastError().empty());

    constexpr i32 size = 64;
    FramebufferOptions options;
    options.isDepth = false;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    target.bind();
    target.setViewport();
    background.setHdrOutput(false);
    background.draw(size, size, 0.0f, 0u);
    Framebuffer::BindDefault();

    const Image image = target.readPixels();
    const std::array<u8, 4> center = image.getPixel(size / 2, size / 2);

    INFO("Mitte: " << static_cast<int>(center[0]) << ", " << static_cast<int>(center[1])
                   << ", " << static_cast<int>(center[2]));
    // Die alte Fassung (gruen) muss weiterhin gerendert werden.
    REQUIRE(center[1] > 100);
    REQUIRE(center[1] > center[0]);
    REQUIRE(center[1] > center[2]);

    std::error_code error;
    std::filesystem::remove(path, error);
}
