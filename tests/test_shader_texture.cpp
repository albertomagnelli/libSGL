#include <catch_amalgamated.hpp>

#include <array>
#include <cstdlib>
#include <filesystem>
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
    BeginBatch2d();
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, Color{255, 0, 0, 255});
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, Color{0, 255, 0, 255});
    EndBatch2d();
    BeginRender2d();
    EndRender2d();

    std::array<u8, 4> pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[1] > 200);
    REQUIRE(pixel[0] < 50);

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Umgekehrte Reihenfolge: Rot liegt vorne.
    BeginBatch2d();
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, Color{0, 255, 0, 255});
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, Color{255, 0, 0, 255});
    EndBatch2d();
    BeginRender2d();
    EndRender2d();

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

    BeginBatch2d();
    DrawEllipse(vec2(width * 0.5f, height * 0.5f), width * 0.4f, height * 0.3f, YELLOW);
    EndBatch2d();
    BeginRender2d();
    EndRender2d();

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

    BeginBatch2d();
    DrawPolygon(std::span<const vec2>(concave), MAGENTA);
    EndBatch2d();
    BeginRender2d();
    EndRender2d();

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

    BeginBatch2d();
    DrawPolygon(std::span<const vec2>(outer), std::span<const std::span<const vec2>>(holes),
                MAGENTA);
    EndBatch2d();
    BeginRender2d();
    EndRender2d();

    pixel = readScreenPixel(8, 8);
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[2] > 200);

    pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[0] < 50);
    REQUIRE(pixel[1] < 50);
    REQUIRE(pixel[2] < 50);

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    BeginBatch2d();
    DrawTriangle(vec2(width * 0.5f, 4.0f), vec2(width - 4.0f, height - 4.0f),
                 vec2(4.0f, height - 4.0f), ORANGE);
    EndBatch2d();
    BeginRender2d();
    EndRender2d();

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
    BeginBatch2d();
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, BLUE);
    DrawLine(vec2(0.0f, height * 0.5f), vec2(width, height * 0.5f), WHITE, 1.0f);
    EndBatch2d();
    BeginRender2d();
    EndRender2d();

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
    BeginBatch2d();
    DrawLine(vec2(0.0f, height * 0.5f), vec2(width, height * 0.5f), RED, 5.0f);
    EndBatch2d();
    BeginRender2d();
    EndRender2d();

    pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[1] < 50);

    // Rechteck-Outline mit dicker Linie.
    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    BeginBatch2d();
    DrawRectangleLines(Rectangle{0.0f, 0.0f, width, height}, BLUE, 5.0f);
    EndBatch2d();
    BeginRender2d();
    EndRender2d();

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
    BeginBatch2d();
    DrawRectangleRounded(rounded, 0.5f, MAGENTA, 12);
    EndBatch2d();
    BeginRender2d();
    EndRender2d();

    std::array<u8, 4> pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[2] > 200);

    pixel = readScreenPixel(4, 4);
    REQUIRE(pixel[0] < 50);
    REQUIRE(pixel[1] < 50);
    REQUIRE(pixel[2] < 50);

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    BeginBatch2d();
    DrawRectangleRoundedLines(rounded, 0.5f, WHITE, 5.0f, 12);
    EndBatch2d();
    BeginRender2d();
    EndRender2d();

    pixel = readScreenPixel(centerX, 4);
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[1] > 200);
    REQUIRE(pixel[2] > 200);

    pixel = readScreenPixel(centerX, centerY);
    REQUIRE(pixel[0] < 50);
    REQUIRE(pixel[1] < 50);
    REQUIRE(pixel[2] < 50);
}

TEST_CASE("Render2d trennt Sammlung und Rendering", "[gl][render2d]") {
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
    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const f32 width  = static_cast<f32>(size.x);
    const f32 height = static_cast<f32>(size.y);
    const i32 centerX = size.x / 2;
    const i32 centerY = size.y / 2;

    const auto readCenter = [&]() {
        std::array<u8, 4> pixel{};
        gl::glReadPixels(centerX, size.y - 1 - centerY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                         pixel.data());
        return pixel;
    };

    BeginBatch2d();
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, RED);
    EndBatch2d();

    // Nur gesammelt, noch nicht gezeichnet.
    std::array<u8, 4> pixel = readCenter();
    REQUIRE(pixel[0] < 50);
    REQUIRE(pixel[1] < 50);
    REQUIRE(pixel[2] < 50);

    BeginRender2d();
    EndRender2d();

    pixel = readCenter();
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[1] < 50);

    // Mehrfaches Rendern desselben Batches ist erlaubt.
    BeginRender2d();
    EndRender2d();
    pixel = readCenter();
    REQUIRE(pixel[0] > 200);
}

TEST_CASE("Render2d-Klasse rendert eigene Batches", "[gl][render2d]") {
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

    const auto readCenter = [&]() {
        std::array<u8, 4> pixel{};
        gl::glReadPixels(centerX, size.y - 1 - centerY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                         pixel.data());
        return pixel;
    };

    Batch2d  first;
    Batch2d  second;
    Render2d renderer(&first);

    BeginBatch2d(&first);
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, RED);
    EndBatch2d();

    BeginBatch2d(&second);
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, GREEN);
    EndBatch2d();

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    renderer.begin();
    renderer.end();

    std::array<u8, 4> pixel = readCenter();
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[1] < 50);

    renderer.begin(&second);
    renderer.end();

    pixel = readCenter();
    REQUIRE(pixel[1] > 200);
    REQUIRE(pixel[0] < 50);

    renderer.begin(&first);
    renderer.end();

    pixel = readCenter();
    REQUIRE(pixel[0] > 200);
    REQUIRE(pixel[1] < 50);
}

TEST_CASE("Draw ohne Batch und Rendern waehrend Collection werden ignoriert", "[gl][render2d]") {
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
    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const f32 width  = static_cast<f32>(size.x);
    const f32 height = static_cast<f32>(size.y);
    const i32 centerX = size.x / 2;
    const i32 centerY = size.y / 2;

    const auto readCenter = [&]() {
        std::array<u8, 4> pixel{};
        gl::glReadPixels(centerX, size.y - 1 - centerY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                         pixel.data());
        return pixel;
    };

    // Kein aktiver Batch -> Draw wird ignoriert.
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, RED);

    std::array<u8, 4> pixel = readCenter();
    REQUIRE(pixel[0] < 50);

    // Rendern waehrend der Collection ist ein No-op.
    BeginBatch2d();
    DrawRectangle(Rectangle{0.0f, 0.0f, width, height}, RED);
    BeginRender2d();
    EndRender2d();

    pixel = readCenter();
    REQUIRE(pixel[0] < 50);

    EndBatch2d();

    // Erst nach EndBatch2d + BeginRender2d/EndRender2d wird gezeichnet.
    BeginRender2d();
    EndRender2d();

    pixel = readCenter();
    REQUIRE(pixel[0] > 200);
}

TEST_CASE("DrawText mit Default-Font2d, Bitmap-Font und SDF", "[gl][text]") {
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

    const auto countVisiblePixels = [&]() {
        std::vector<u8> pixels(static_cast<std::size_t>(size.x) *
                               static_cast<std::size_t>(size.y) * 4u);
        gl::glReadPixels(0, 0, size.x, size.y, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

        i32 visible = 0;
        for (std::size_t i = 0; i < pixels.size(); i += 4) {
            if ((pixels[i] > 10) || (pixels[i + 1] > 10) || (pixels[i + 2] > 10)) ++visible;
        }
        return visible;
    };

    // Default-Font2d, beim Window::Create aus den eingebetteten TTF-Daten geladen.
    REQUIRE(GetDefaultFont2d() != nullptr);

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    BeginBatch2d();
    DrawText("Test", vec2(2.0f, 2.0f), 32.0f, WHITE);
    EndBatch2d();
    REQUIRE_FALSE(GetDefaultBatch2d().isEmpty());

    BeginRender2d();
    EndRender2d();
    REQUIRE(countVisiblePixels() > 0);

    // Bitmap-Font aus dem eingebetteten TTF-Atlas.
    const Font bitmap = Font::LoadDefault();
    REQUIRE(bitmap.isValid());

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    BeginBatch2d();
    DrawText(bitmap, "A", vec2(2.0f, 2.0f), 32.0f, WHITE);
    EndBatch2d();
    BeginRender2d();
    EndRender2d();
    REQUIRE(countVisiblePixels() > 0);

    // Synthetischer SDF-Font: voll gefuelltes Distanzfeld.
    Image sdfAtlas(16, 16, ImageFormat::Gray);
    sdfAtlas.fill(255);

    FontMetrics metrics;
    metrics.size      = 16.0f;
    metrics.ascent    = 16.0f;
    metrics.descent   = 4.0f;
    metrics.lineHeight = 20.0f;

    Font sdf = Font::FromSdf(std::move(sdfAtlas), metrics, 4.0f);

    Glyph glyph;
    glyph.codepoint = 'A';
    glyph.atlas     = Rectangle{0.0f, 0.0f, 16.0f, 16.0f};
    glyph.bearing   = vec2(0.0f, 16.0f);
    glyph.advance   = 16.0f;
    sdf.addGlyph(glyph);
    REQUIRE(sdf.isValid());
    REQUIRE(sdf.isSdf());

    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    BeginBatch2d();
    DrawText(sdf, "A", vec2(2.0f, 2.0f), 16.0f, WHITE);
    EndBatch2d();
    BeginRender2d();
    EndRender2d();
    REQUIRE(countVisiblePixels() > 0);

    // Shape, Bitmap-Text und Font2d-Text in einem Batch.
    gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    BeginBatch2d();
    DrawRectangle(Rectangle{0.0f, 0.0f, static_cast<f32>(size.x), static_cast<f32>(size.y)},
                  Color{0, 0, 40, 255});
    DrawText(bitmap, "A", vec2(2.0f, 2.0f), 24.0f, WHITE);
    DrawText(*GetDefaultFont2d(), "B", vec2(28.0f, 2.0f), 24.0f, YELLOW);
    EndBatch2d();
    BeginRender2d();
    EndRender2d();
    REQUIRE(countVisiblePixels() > 0);
}

TEST_CASE("DrawText ohne Batch und SetDefaultFont2d", "[gl][text]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    GlTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    // Ohne BeginBatch2d wird nichts gesammelt.
    Batch2d batch;
    DrawText("ohne Batch", vec2(0.0f, 0.0f), 16.0f, WHITE);
    REQUIRE(batch.isEmpty());

    // Der eingebettete Default-Font2d ist nach Window::Create vorhanden.
    REQUIRE(GetDefaultFont2d() != nullptr);

    // Eine Systemschrift ersetzt den Default, sofern vorhanden.
    const std::filesystem::path path = FindSystemFont();
    if (path.empty()) {
        SKIP("Keine Systemschrift gefunden.");
    }

    const Font2d* before = GetDefaultFont2d();
    SetDefaultFont2d(Font2d::FromFile(path));

    const Font2d* after = GetDefaultFont2d();
    REQUIRE(after != nullptr);
    REQUIRE(after == before);
    REQUIRE(after->isValid());

    // Ein ungueltiger Font wird abgelehnt, der Default bleibt erhalten.
    SetDefaultFont2d(Font2d{});
    REQUIRE(GetDefaultFont2d() == before);
    REQUIRE(GetDefaultFont2d()->isValid());
}

TEST_CASE("Bezier- und Catmull-Rom-Splines zeichnen", "[gl][splines]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    GlTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    const ivec2 size = context.window->getFramebufferSize();
    REQUIRE(size.x >= 64);
    REQUIRE(size.y >= 64);

    gl::glViewport(0, 0, size.x, size.y);
    gl::glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

    const auto readScreenPixel = [&](const i32 x, const i32 screenY) {
        std::array<u8, 4> pixel{};
        gl::glReadPixels(x, size.y - 1 - screenY, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        return pixel;
    };

    const auto countLitPixels = [&]() {
        std::vector<u8> pixels(static_cast<std::size_t>(size.x) *
                               static_cast<std::size_t>(size.y) * 4u);
        gl::glReadPixels(0, 0, size.x, size.y, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

        i32 lit = 0;
        for (std::size_t i = 0; i < pixels.size(); i += 4) {
            if ((pixels[i] > 10) || (pixels[i + 1] > 10) || (pixels[i + 2] > 10)) ++lit;
        }
        return lit;
    };

    const auto renderBatch = [&](Batch2d& batch) {
        EndBatch2d();
        BeginRender2d(&batch);
        EndRender2d();
    };

    // Klassisch: kollineare Kontrollpunkte ergeben eine gerade Linie.
    {
        const std::array<vec2, 4> points = {{
            {4.0f, 16.0f}, {20.0f, 16.0f}, {44.0f, 16.0f}, {60.0f, 16.0f},
        }};

        gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        Batch2d batch;
        BeginBatch2d(&batch);
        DrawBezierSpline(std::span<const vec2>(points), RED, 5.0f);
        REQUIRE(batch.getCommandCount() == 1);
        renderBatch(batch);

        const std::array<u8, 4> pixel = readScreenPixel(32, 16);
        REQUIRE(pixel[0] > 200);
        REQUIRE(pixel[1] < 100);
    }

    // Catmull-Rom: die Kurve laeuft durch alle Eingabepunkte.
    {
        const std::array<vec2, 3> points = {{
            {8.0f, 32.0f}, {32.0f, 8.0f}, {56.0f, 32.0f},
        }};

        gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        Batch2d batch;
        BeginBatch2d(&batch);
        DrawCatmullRomSpline(std::span<const vec2>(points), GREEN, 5.0f);
        REQUIRE(batch.getCommandCount() == 1);
        renderBatch(batch);

        const std::array<u8, 4> pixel = readScreenPixel(32, 8);
        REQUIRE(pixel[1] > 150);
        REQUIRE(pixel[0] < 100);
    }

    // Zwei Punkte bei Catmull-Rom: gerade Linie.
    {
        const std::array<vec2, 2> points = {{
            {4.0f, 56.5f}, {60.0f, 56.5f},
        }};

        gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        Batch2d batch;
        BeginBatch2d(&batch);
        DrawCatmullRomSpline(std::span<const vec2>(points), YELLOW, 3.0f);
        REQUIRE(batch.getCommandCount() == 1);
        renderBatch(batch);

        const std::array<u8, 4> pixel = readScreenPixel(32, 56);
        REQUIRE(pixel[0] > 200);
        REQUIRE(pixel[1] > 200);
    }

    // Ungueltige Punktzahl: keine Commands, kein Draw.
    {
        const std::array<vec2, 5> points = {{
            {4.0f, 8.0f}, {16.0f, 8.0f}, {28.0f, 8.0f}, {40.0f, 8.0f}, {52.0f, 8.0f},
        }};

        Batch2d batch;
        BeginBatch2d(&batch);
        DrawBezierSpline(std::span<const vec2>(points), WHITE);
        EndBatch2d();
        REQUIRE(batch.isEmpty());
    }

    // segmentsPerCurve = 0 nutzt den Default.
    {
        const std::array<vec2, 4> points = {{
            {4.0f, 8.0f}, {20.0f, 48.0f}, {44.0f, 8.0f}, {60.0f, 48.0f},
        }};

        Batch2d batch;
        BeginBatch2d(&batch);
        DrawBezierSpline(std::span<const vec2>(points), WHITE, 1.0f, 0);
        REQUIRE(batch.getCommandCount() == 1);
        EndBatch2d();
    }

    // Dickere Linie deckt mehr Pixel ab.
    {
        const std::array<vec2, 4> points = {{
            {4.0f, 50.0f}, {20.0f, 10.0f}, {44.0f, 60.0f}, {60.0f, 30.0f},
        }};

        Batch2d thin;
        gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        BeginBatch2d(&thin);
        DrawBezierSpline(std::span<const vec2>(points), WHITE, 1.0f);
        renderBatch(thin);
        const i32 thinPixels = countLitPixels();

        Batch2d thick;
        gl::glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        BeginBatch2d(&thick);
        DrawBezierSpline(std::span<const vec2>(points), WHITE, 5.0f);
        renderBatch(thick);
        const i32 thickPixels = countLitPixels();

        REQUIRE(thinPixels > 0);
        REQUIRE(thickPixels > thinPixels);
    }
}
