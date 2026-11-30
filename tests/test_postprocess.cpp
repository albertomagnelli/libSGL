#include <catch_amalgamated.hpp>

#include <memory>
#include <string_view>

#include <sgl/Framebuffer.hpp>
#include <sgl/GL.hpp>
#include <sgl/Image.hpp>
#include <sgl/PostProcess.hpp>
#include <sgl/Texture.hpp>
#include <sgl/Window.hpp>

using namespace sgl;

namespace {

struct PostTestContext {
    PostTestContext() {
        if (auto result = Init(); !result)
            return;

        WindowHints hints;
        hints.width = 160;
        hints.height = 160;
        hints.title = "sgl postprocess test";
        hints.visible = false;
        hints.contextVersionMajor = 3;
        hints.contextVersionMinor = 3;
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

    ~PostTestContext() {
        window.reset();
        Terminate();
    }

    std::unique_ptr<Window> window;
};

void ClearGlErrors() {
    while (gl::glGetError != nullptr && gl::glGetError() != GL_NO_ERROR) {
    }
}

} // namespace

TEST_CASE("PostProcess-Standardwerte", "[postprocess]") {
    const PostProcessSettings settings;
    REQUIRE(settings.toneMap == ToneMapMode::Reinhard);
    REQUIRE(settings.exposure == Catch::Approx(1.0f));
    REQUIRE(settings.outputSrgb);
    REQUIRE(settings.bloom.enabled);
    REQUIRE(settings.vignette.intensity == Catch::Approx(0.0f));
    REQUIRE(std::string_view(ToString(ToneMapMode::Aces)) == "ACES");

    PostPipeline pipeline;
    REQUIRE_FALSE(pipeline.isReady());
    REQUIRE_FALSE(pipeline.isHdr());
    REQUIRE(pipeline.getStats().passes == 0);
}

TEST_CASE("PostPipeline rendert Tonemap, Bloom, Vignette und CRT", "[postprocess][gl]") {
    PostTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }
    ClearGlErrors();

    Framebuffer source(64, 64, {.isDepth = false, .isHdr = true});
    REQUIRE(source.isValid());
    source.clear(Color{255, 255, 255, 255});

    Framebuffer destination(64, 64, {.isDepth = false});
    REQUIRE(destination.isValid());
    destination.bind();
    gl::glViewport(0, 0, 64, 64);

    PostProcessSettings settings;
    settings.bloom.enabled = false;
    settings.exposure = 1.0f;

    PostPipeline pipeline;
    pipeline.apply(source.getColorTexture(0), settings);

    REQUIRE(pipeline.isReady());
    REQUIRE(pipeline.getStats().passes == 1);
    REQUIRE(pipeline.getStats().drawCalls == 1);

    const Image pixels = destination.readPixels();
    REQUIRE(pixels.getWidth() == 64);
    const std::array<u8, 4> center = pixels.getPixel(32, 32);
    REQUIRE(center[0] > 100);
    REQUIRE(center[1] > 100);
    REQUIRE(center[2] > 100);
    REQUIRE(gl::glGetError() == GL_NO_ERROR);

    // Bloom + Vignette + CRT auf demselben Kontext.
    constexpr i32 width = 96;
    constexpr i32 height = 64;
    source = Framebuffer(width, height, {.isDepth = false, .isHdr = true});
    source.clear(Color{255, 180, 120, 255});
    destination = Framebuffer(width, height, {.isDepth = false});
    destination.bind();
    gl::glViewport(0, 0, width, height);

    PostProcessSettings effects;
    effects.bloom.enabled = true;
    effects.bloom.threshold = 0.5f;
    effects.bloom.intensity = 0.8f;
    effects.bloom.iterations = 2;
    effects.vignette.intensity = 0.4f;
    effects.crt.scanlines = 0.2f;

    pipeline.apply(source.getColorTexture(0), effects);

    REQUIRE(pipeline.isReady());
    REQUIRE(pipeline.isHdr());
    REQUIRE(pipeline.getStats().bloomSteps == 4);
    REQUIRE(pipeline.getStats().passes == 6);
    REQUIRE(pipeline.getStats().drawCalls == 6);

    const Image effectPixels = destination.readPixels();
    const std::array<u8, 4> effectCenter = effectPixels.getPixel(width / 2, height / 2);
    REQUIRE(effectCenter[0] > 0);
    REQUIRE(gl::glGetError() == GL_NO_ERROR);

    // Auflösungswechsel muss die Zwischenziele neu anlegen.
    Framebuffer larger(128, 128, {.isDepth = false, .isHdr = true});
    larger.clear(Color{200, 200, 255, 255});
    destination = Framebuffer(128, 128, {.isDepth = false});
    destination.bind();
    gl::glViewport(0, 0, 128, 128);
    pipeline.apply(larger.getColorTexture(0), effects);
    REQUIRE(pipeline.isReady());
    REQUIRE(gl::glGetError() == GL_NO_ERROR);
}
