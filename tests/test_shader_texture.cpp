#include <catch_amalgamated.hpp>

#include <array>
#include <cstdlib>
#include <memory>
#include <string>

#include <sgl/GL.hpp>
#include <sgl/Shader.hpp>
#include <sgl/Texture.hpp>
#include <sgl/sgl.hpp>

using namespace sgl;

namespace {

struct GlTestContext {
    GlTestContext() {
        sgl::SetInitHint(sgl::InitHint::Platform, static_cast<i64>(sgl::Platform::X11));
        if (auto result = sgl::Init(); !result) {
            return;
        }
        sgl::WindowHints hints;
        hints.width = 64;
        hints.height = 64;
        hints.title = "sgl shader/texture test";
        hints.visible = false;
        hints.contextVersionMajor = 4;
        hints.contextVersionMinor = 6;
        hints.contextProfile = sgl::ContextProfile::Core;
        auto window = sgl::Window::Create(hints);
        if (!window) {
            sgl::Terminate();
            return;
        }
        this->window = std::move(*window);
        this->window->makeContextCurrent();
        gl::Load();

#ifndef NDEBUG
        if (gl::glDebugMessageCallback != nullptr) {
            REQUIRE(gl::glIsEnabled(GL_DEBUG_OUTPUT) == GL_TRUE);
        }
#endif
    }

    ~GlTestContext() {
        window.reset();
        sgl::Terminate();
    }

    std::unique_ptr<sgl::Window> window;
};

} // namespace

TEST_CASE("Shader und Texture arbeiten mit einem aktuellen GL-Kontext", "[gl][shader][texture]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    GlTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }
    REQUIRE(gl::glCreateShader != nullptr);
    REQUIRE(gl::glCreateTextures != nullptr);

    SECTION("Shader kompilieren, linken und Uniform setzen") {
        const std::string source = R"(
#pragma stage vertex
layout(location = 0) in vec3 aPosition;
void main() {
    gl_Position = vec4(aPosition, 1.0);
}

#pragma stage fragment
layout(location = 0) out vec4 fragColor;
uniform vec4 uColor;
void main() {
    fragColor = uColor;
}
)";

        Shader shader = Shader::FromSource(source);
        REQUIRE(shader.isValid());
        REQUIRE(shader.hasUniform("uColor"));
        shader.use();
        shader.setUniform("uColor", vec4(0.25f, 0.5f, 0.75f, 1.0f));
        REQUIRE(shader.getUniformType("uColor") == GL_FLOAT_VEC4);
    }

    SECTION("Texture2d aus Image hochladen und zurücklesen") {
        Image image(2, 2, ImageFormat::Rgba);
        image.fill(std::array<u8, 4>{10, 20, 30, 255});
        image.setChannel(1, 1, 0, 200);

        TextureOptions options;
        options.mipmaps = MipmapMode::None;
        Texture2d texture = Texture2d::FromImage(image, options);
        REQUIRE(texture.isValid());
        REQUIRE(texture.getWidth() == 2);
        REQUIRE(texture.getHeight() == 2);

        const Image read = texture.readBack();
        REQUIRE(read.getWidth() == 2);
        REQUIRE(read.getHeight() == 2);
        REQUIRE(read.getChannel(0, 0, 0) == 10);
        REQUIRE(read.getChannel(1, 1, 0) == 200);
    }
}

TEST_CASE("Shape-Batch bestimmt die Tiefe aus der Reihenfolge", "[gl][shapes]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    GlTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    const ivec2 size = context.window->getFramebufferSize();
    REQUIRE(size.x > 4);
    REQUIRE(size.y > 4);

    gl::glViewport(0, 0, size.x, size.y);
    gl::glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

    const f32 width  = static_cast<f32>(size.x);
    const f32 height = static_cast<f32>(size.y);
    const i32 centerX = size.x / 2;
    const i32 centerY = size.y / 2;

    const auto readScreenPixel = [&](const i32 x, const i32 screenY) {
        std::array<u8, 4> pixel{};
        gl::glReadPixels(x, size.y - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        return pixel;
    };

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Rot zuerst, Gruen danach: Gruen liegt automatisch vorne.
    BeginShapes();
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, Color{255, 0, 0, 255});
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, Color{0, 255, 0, 255});
    EndShapes();

    std::array<u8, 4> pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[1] > 200);
    REQUIRE(pixel[0] < 50);

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Umgekehrte Reihenfolge: Rot liegt vorne.
    BeginShapes();
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, Color{0, 255, 0, 255});
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, Color{255, 0, 0, 255});
    EndShapes();

    pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[1] < 50);
}

TEST_CASE("Shape-Batch zeichnet Ellipsen, Dreiecke und konkave Polygone", "[gl][shapes]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    GlTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    const ivec2 size = context.window->getFramebufferSize();
    REQUIRE(size.x > 8);
    REQUIRE(size.y > 8);

    gl::glViewport(0, 0, size.x, size.y);
    gl::glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const f32 width  = static_cast<f32>(size.x);
    const f32 height = static_cast<f32>(size.y);
    const i32 centerX = size.x / 2;
    const i32 centerY = size.y / 2;

    const auto readScreenPixel = [&](const i32 x, const i32 screenY) {
        std::array<u8, 4> pixel{};
        gl::glReadPixels(x, size.y - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        return pixel;
    };

    BeginShapes();
    DrawEllipse(vec2(width * 0.5f, height * 0.5f), width * 0.4f, height * 0.3f, YELLOW);
    EndShapes();

    std::array<u8, 4> pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[1] > 200);
    REQUIRE(pixel[2] < 50);

    pixel = readScreenPixel(0, 0);
    REQUIRE(pixel[0] < 50);
    REQUIRE(pixel[1] < 50);
    REQUIRE(pixel[2] < 50);

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const std::array<vec2, 6> concave = {{
        {4.0f, 4.0f},
        {width - 4.0f, 4.0f},
        {width - 4.0f, height * 0.5f},
        {width * 0.5f, height * 0.5f},
        {width * 0.5f, height - 4.0f},
        {4.0f, height - 4.0f},
    }};

    BeginShapes();
    DrawPolygon(std::span<const vec2>(concave), MAGENTA);
    EndShapes();

    pixel = readScreenPixel(8, 8);
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[2] > 200);

    pixel = readScreenPixel(size.x - 8, size.y - 8);
    REQUIRE(pixel[0] < 50);
    REQUIRE(pixel[1] < 50);
    REQUIRE(pixel[2] < 50);

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const std::array<vec2, 4> outer = {{
        {4.0f, 4.0f},
        {width - 4.0f, 4.0f},
        {width - 4.0f, height - 4.0f},
        {4.0f, height - 4.0f},
    }};
    const std::array<vec2, 4> hole = {{
        {width * 0.3f, height * 0.3f},
        {width * 0.7f, height * 0.3f},
        {width * 0.7f, height * 0.7f},
        {width * 0.3f, height * 0.7f},
    }};
    const std::array<std::span<const vec2>, 1> holes = {{
        std::span<const vec2>(hole),
    }};

    BeginShapes();
    DrawPolygon(std::span<const vec2>(outer), std::span<const std::span<const vec2>>(holes),
                MAGENTA);
    EndShapes();

    pixel = readScreenPixel(8, 8);
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[2] > 200);

    pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[0] < 50);
    REQUIRE(pixel[1] < 50);
    REQUIRE(pixel[2] < 50);

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    BeginShapes();
    DrawTriangle(vec2(width * 0.5f, 4.0f), vec2(width - 4.0f, height - 4.0f),
                 vec2(4.0f, height - 4.0f), ORANGE);
    EndShapes();

    pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[1] > 100);
    REQUIRE(pixel[2] < 50);
}

TEST_CASE("Shape-Batch zeichnet duenne und dicke Linien sowie Outlines", "[gl][shapes]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    GlTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    const ivec2 size = context.window->getFramebufferSize();
    REQUIRE(size.x > 16);
    REQUIRE(size.y > 16);

    gl::glViewport(0, 0, size.x, size.y);
    gl::glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

    const f32 width  = static_cast<f32>(size.x);
    const f32 height = static_cast<f32>(size.y);
    const i32 centerX = size.x / 2;
    const i32 centerY = size.y / 2;

    const auto readScreenPixel = [&](const i32 x, const i32 screenY) {
        std::array<u8, 4> pixel{};
        gl::glReadPixels(x, size.y - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        return pixel;
    };

    // Duenne Linie vor einem Rechteck: gemischter Batch aus Dreiecken und
    // GL_LINES. Die Linie ist spaeter dran und liegt damit vorne.
    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    BeginShapes();
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, BLUE);
    DrawLine(vec2(0.0f, height * 0.5f), vec2(width, height * 0.5f), WHITE, 1.0f);
    EndShapes();

    std::array<u8, 20> column{};
    gl::glReadPixels(centerX, centerY - 2, 1, 5, GL_RGBA, GL_UNSIGNED_BYTE, column.data());

    bool foundWhite = false;
    for (i32 i = 0; i < 5; ++i) {
        if ((column[static_cast<std::size_t>(i) * 4 + 0] > 200) &&
            (column[static_cast<std::size_t>(i) * 4 + 1] > 200) &&
            (column[static_cast<std::size_t>(i) * 4 + 2] > 200)) {
            foundWhite = true;
        }
    }
    REQUIRE(foundWhite);

    std::array<u8, 4> pixel = readScreenPixel(centerX, centerY + 8);
    REQUIRE(pixel[2] > 200);

    // Dicke Linie: Dreiecks-Quads.
    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    BeginShapes();
    DrawLine(vec2(0.0f, height * 0.5f), vec2(width, height * 0.5f), RED, 5.0f);
    EndShapes();

    pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[1] < 50);

    // Rechteck-Outline mit dicker Linie.
    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    BeginShapes();
    DrawRectangleLines(Rectangle{0.0f, 0.0f, width, height}, BLUE, 5.0f);
    EndShapes();

    pixel = readScreenPixel(1, 1);
    REQUIRE(pixel[2] > 200);
    REQUIRE(pixel[0] < 50);

    pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[0] < 50);
    REQUIRE(pixel[1] < 50);
    REQUIRE(pixel[2] < 50);
}

TEST_CASE("Shape-Batch zeichnet Rechtecke mit runden Ecken", "[gl][shapes]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    GlTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    const ivec2 size = context.window->getFramebufferSize();
    REQUIRE(size.x > 32);
    REQUIRE(size.y > 32);

    gl::glViewport(0, 0, size.x, size.y);
    gl::glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

    const f32 width  = static_cast<f32>(size.x);
    const f32 height = static_cast<f32>(size.y);
    const i32 centerX = size.x / 2;
    const i32 centerY = size.y / 2;

    const auto readScreenPixel = [&](const i32 x, const i32 screenY) {
        std::array<u8, 4> pixel{};
        gl::glReadPixels(x, size.y - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        return pixel;
    };

    const Rectangle rounded{4.0f, 4.0f, width - 8.0f, height - 8.0f};

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    BeginShapes();
    DrawRectangleRounded(rounded, 0.5f, MAGENTA, 12);
    EndShapes();

    std::array<u8, 4> pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[2] > 200);

    pixel = readScreenPixel(4, 4);
    REQUIRE(pixel[0] < 50);
    REQUIRE(pixel[1] < 50);
    REQUIRE(pixel[2] < 50);

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    BeginShapes();
    DrawRectangleRoundedLines(rounded, 0.5f, WHITE, 5.0f, 12);
    EndShapes();

    pixel = readScreenPixel(centerX, 4);
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[1] > 200);
    REQUIRE(pixel[2] > 200);

    pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[0] < 50);
    REQUIRE(pixel[1] < 50);
    REQUIRE(pixel[2] < 50);
}
