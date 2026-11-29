#include <catch_amalgamated.hpp>

#include <array>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>

#include <glm/gtc/matrix_transform.hpp>

#include <sgl/GL.hpp>
#include <sgl/SkyDome.hpp>
#include <sgl/Skybox.hpp>
#include <sgl/sgl.hpp>

using namespace sgl;

namespace {

struct SkyTestContext {
    SkyTestContext() {
        sgl::SetInitHint(sgl::InitHint::Platform, static_cast<i64>(sgl::Platform::X11));
        if (auto result = sgl::Init(); !result)
            return;

        sgl::WindowHints hints;
        hints.width = 96;
        hints.height = 96;
        hints.title = "sgl sky test";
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
    }

    ~SkyTestContext() {
        window.reset();
        sgl::Terminate();
    }

    std::unique_ptr<sgl::Window> window;
};

i32 Luminance(const std::array<u8, 4>& pixel) {
    return static_cast<i32>(pixel[0]) + pixel[1] + pixel[2];
}

} // namespace

TEST_CASE("SkyDome rendert den Hintergrund in Forward und Deferred", "[gl][sky]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    SkyTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    SkyDome sky;
    SkyDome::Config config;
    config.timeOfDay = 12.0f;
    config.noiseSize = 16;
    config.cloudSteps = 4;
    config.clouds = false;
    config.stars = false;
    config.hdrOutput = true;
    REQUIRE(sky.create(config));
    REQUIRE(sky.isValid());
    // Wolken sind aus: kein Compute-Volumen noetig.
    REQUIRE(sky.noiseTexture() == 0);

    Batch3d batch;
    BeginBatch3d(&batch);
    DrawCube(glm::translate(mat4(1.0f), vec3(0.0f, 0.0f, 0.0f)), Color{255, 120, 60, 255});
    EndBatch3d();

    constexpr i32 size = 96;
    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 1.0f, 5.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.shading = ShadingModel::Phong;
    settings.shadows.mode = ShadowMode::None;
    settings.pointShadows.enabled = false;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;
    settings.clearColor = Color{0, 0, 0, 255};
    settings.exposure = 1.0f;
    settings.skyDome = &sky;

    for (const RenderPath path : {RenderPath::Forward, RenderPath::Deferred}) {
        settings.path = path;

        target.bind();
        target.setViewport();
        BeginRender3d(&batch, settings);
        EndRender3d();
        Framebuffer::BindDefault();

        const Image image = target.readPixels();
        const std::array<u8, 4> corner = image.getPixel(2, 2);
        const std::array<u8, 4> center = image.getPixel(size / 2, size / 2);

        INFO("Pfad " << static_cast<int>(path) << ", Ecke " << Luminance(corner) << ", Mitte "
                     << Luminance(center));
        REQUIRE(Luminance(corner) > 20);
        REQUIRE(center != corner);
    }

    // Auch ohne Geometrie muss der Himmel gerendert werden.
    Batch3d empty;
    BeginBatch3d(&empty);
    EndBatch3d();

    target.bind();
    target.setViewport();
    BeginFrame3d(settings);
    SubmitBatch3d(empty);
    EndFrame3d();
    Framebuffer::BindDefault();

    const Image skyOnly = target.readPixels();
    REQUIRE(Luminance(skyOnly.getPixel(2, 2)) > 20);
    REQUIRE(GetLastRender3dStats().instances == 0);

    sky.unload();
}

TEST_CASE("Skybox laedt sechs Flaechen und rendert den Hintergrund", "[gl][sky]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    SkyTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl-skybox-test";
    std::filesystem::remove_all(directory);

    for (const char* name : {"right", "left", "top", "bottom", "front", "back"}) {
        Image face(2, 2, ImageFormat::Rgba);
        face.fill(std::array<u8, 4>{40, 80, 160, 255});
        ImageIO::Save(face, directory / (std::string(name) + ".png"));
    }

    Skybox skybox;
    REQUIRE(skybox.loadFromDirectory(directory.string()));
    REQUIRE(skybox.isValid());
    REQUIRE(skybox.faceCount() == 6);

    Batch3d batch;
    BeginBatch3d(&batch);
    DrawCube(glm::translate(mat4(1.0f), vec3(0.0f, 0.0f, 0.0f)), Color{255, 120, 60, 255});
    EndBatch3d();

    constexpr i32 size = 96;
    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 1.0f, 5.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.shading = ShadingModel::Phong;
    settings.shadows.mode = ShadowMode::None;
    settings.pointShadows.enabled = false;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;
    settings.clearColor = Color{0, 0, 0, 255};
    settings.exposure = 1.0f;
    settings.skybox = &skybox;

    target.bind();
    target.setViewport();
    BeginRender3d(&batch, settings);
    EndRender3d();
    Framebuffer::BindDefault();

    const Image image = target.readPixels();
    const std::array<u8, 4> corner = image.getPixel(2, 2);

    INFO("Ecke " << static_cast<int>(corner[0]) << "," << static_cast<int>(corner[1]) << ","
                 << static_cast<int>(corner[2]));
    REQUIRE(Luminance(corner) > 20);
    REQUIRE(corner[2] > corner[0]);

    skybox.unload();
    std::filesystem::remove_all(directory);
}

TEST_CASE("Skybox ordnet die sechs Flaechen korrekt zu", "[gl][sky]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    SkyTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    const std::filesystem::path directory =
        std::filesystem::temp_directory_path() / "sgl-skybox-faces";
    std::filesystem::remove_all(directory);

    // Alle Flaechen blau, nur -Z (back) rot. Die Kamera blickt entlang -Z.
    for (const char* name : {"right", "left", "top", "bottom", "front"}) {
        Image face(2, 2, ImageFormat::Rgba);
        face.fill(std::array<u8, 4>{0, 0, 255, 255});
        ImageIO::Save(face, directory / (std::string(name) + ".png"));
    }
    Image backFace(2, 2, ImageFormat::Rgba);
    backFace.fill(std::array<u8, 4>{255, 0, 0, 255});
    ImageIO::Save(backFace, directory / "back.png");

    Skybox skybox;
    REQUIRE(skybox.loadFromDirectory(directory.string()));
    REQUIRE(skybox.isValid());

    constexpr i32 size = 64;
    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 0.0f, 5.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.shading = ShadingModel::Phong;
    settings.shadows.mode = ShadowMode::None;
    settings.pointShadows.enabled = false;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;
    settings.clearColor = Color{0, 0, 0, 255};
    settings.skybox = &skybox;

    target.bind();
    target.setViewport();
    BeginFrame3d(settings);
    EndFrame3d();
    Framebuffer::BindDefault();

    const Image image = target.readPixels();
    const std::array<u8, 4> center = image.getPixel(size / 2, size / 2);
    INFO("Mitte: " << static_cast<int>(center[0]) << "," << static_cast<int>(center[1]) << ","
                   << static_cast<int>(center[2]));
    REQUIRE(center[0] > center[2]);

    skybox.unload();
    std::filesystem::remove_all(directory);
}
