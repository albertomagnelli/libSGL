#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <string_view>
#include <tuple>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include <sgl/Framebuffer.hpp>
#include <sgl/GL.hpp>
#include <sgl/Render3d.hpp>
#include <sgl/sgl.hpp>

#include "gl/Primitives3d.hpp"

using namespace sgl;


namespace {

struct Render3dTestContext {
    Render3dTestContext() {
        sgl::SetInitHint(sgl::InitHint::Platform, static_cast<i64>(sgl::Platform::X11));
        if (auto result = sgl::Init(); !result) return;

        sgl::WindowHints hints;
        hints.width = 160;
        hints.height = 160;
        hints.title = "sgl render3d test";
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

    ~Render3dTestContext() {
        window.reset();
        sgl::Terminate();
    }

    std::unique_ptr<sgl::Window> window;
};

}  // namespace

TEST_CASE("Camera3d, Aabb und Frustum", "[render3d][math]") {
    Camera3d camera;
    camera.position = vec3(0.0f, 0.0f, 5.0f);
    camera.target = vec3(0.0f);
    camera.fovYDegrees = 60.0f;

    const mat4 viewProjection = camera.projectionMatrix(1.0f) * camera.viewMatrix();
    const Frustum frustum = Frustum::FromViewProjection(viewProjection);

    REQUIRE(frustum.intersects(Aabb{vec3(-0.5f), vec3(0.5f)}));
    REQUIRE(frustum.intersects(Aabb{vec3(-2.0f, -2.0f, -2.0f), vec3(2.0f, 2.0f, 2.0f)}));
    REQUIRE_FALSE(frustum.intersects(Aabb{vec3(10.0f, 10.0f, 10.0f), vec3(11.0f, 11.0f, 11.0f)}));

    const Aabb transformed = Aabb::Transform(Aabb{vec3(-0.5f), vec3(0.5f)},
                                             glm::translate(mat4(1.0f), vec3(2.0f, 3.0f, 4.0f)));
    REQUIRE(transformed.min.x == Catch::Approx(1.5f));
    REQUIRE(transformed.max.z == Catch::Approx(4.5f));
}

TEST_CASE("Render3d zeichnet Forward und Deferred", "[gl][render3d]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    constexpr i32 size = 160;

    FramebufferOptions options;
    options.isDepth = true;

    Framebuffer forwardTarget(size, size, options);
    Framebuffer deferredTarget(size, size, options);
    REQUIRE(forwardTarget.isComplete());
    REQUIRE(deferredTarget.isComplete());

    Batch3d batch;
    BeginBatch3d(&batch);
    DrawBox(vec3(0.0f, -0.65f, 0.0f), vec3(6.0f, 0.1f, 6.0f), Color{90, 100, 110, 255});
    DrawCube(glm::translate(mat4(1.0f), vec3(0.0f, 0.5f, 0.0f)) *
                 glm::rotate(mat4(1.0f), glm::radians(25.0f), vec3(0.0f, 1.0f, 0.0f)),
             Color{240, 150, 60, 255});
    DrawSphere(glm::translate(mat4(1.0f), vec3(1.6f, 0.4f, 0.0f)) *
                   glm::scale(mat4(1.0f), vec3(0.8f)),
               Color{80, 170, 240, 255});
    EndBatch3d();

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 2.6f, 5.5f);
    settings.camera.target = vec3(0.0f, 0.4f, 0.0f);
    settings.camera.fovYDegrees = 45.0f;
    settings.shading = ShadingModel::Pbr;
    settings.path = RenderPath::Forward;
    settings.shadows.mode = ShadowMode::None;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;

    forwardTarget.bind();
    forwardTarget.setViewport();
    BeginRender3d(&batch, settings);
    EndRender3d();
    Framebuffer::BindDefault();

    const Image forwardImage = forwardTarget.readPixels();

    i32 forwardLit = 0;
    i32 forwardBright = 0;
    for (i32 y = 0; y < size; ++y) {
        for (i32 x = 0; x < size; ++x) {
            const std::array<u8, 4> pixel = forwardImage.getPixel(x, y);
            const i32 sum = pixel[0] + pixel[1] + pixel[2];
            if (sum > 90) ++forwardLit;
            if (sum > 300) ++forwardBright;
        }
    }

    REQUIRE(forwardLit > 200);
    REQUIRE(forwardBright > 20);

    const Render3dStats forwardStats = GetLastRender3dStats();
    REQUIRE(forwardStats.instances == 3);
    REQUIRE(forwardStats.visible == 3);
    REQUIRE(forwardStats.culled == 0);
    REQUIRE(forwardStats.drawCalls >= 1);

    settings.path = RenderPath::Deferred;
    settings.bindlessTextures = true;
    deferredTarget.bind();
    deferredTarget.setViewport();
    BeginRender3d(&batch, settings);
    EndRender3d();
    Framebuffer::BindDefault();

    const Image deferredImage = deferredTarget.readPixels();

    i32 deferredBright = 0;
    for (i32 y = 0; y < size; ++y) {
        for (i32 x = 0; x < size; ++x) {
            const std::array<u8, 4> pixel = deferredImage.getPixel(x, y);
            if ((pixel[0] + pixel[1] + pixel[2]) > 300) ++deferredBright;
        }
    }

    REQUIRE(deferredBright > 20);

    // Beide Pfade müssen ähnlich viel helle Geometrie abdecken.
    const i32 difference = std::abs(forwardBright - deferredBright);
    const i32 tolerance = std::max(forwardBright, deferredBright) / 2 + 10;
    REQUIRE(difference < tolerance);
}

TEST_CASE("Render3d GPU-Culling und Primitive", "[gl][render3d]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(160, 160, options);

    Batch3d batch;
    BeginBatch3d(&batch);
    DrawCube(glm::translate(mat4(1.0f), vec3(0.0f, 0.0f, 0.0f)), RED);
    DrawTetrahedron(glm::translate(mat4(1.0f), vec3(2.0f, 0.0f, 0.0f)), GREEN);
    DrawCone(glm::translate(mat4(1.0f), vec3(-2.0f, 0.0f, 0.0f)), BLUE);
    DrawCylinder(glm::translate(mat4(1.0f), vec3(0.0f, 0.0f, -2.0f)), YELLOW);
    // Weit hinter der Kamera: muss gecullt werden.
    DrawCube(glm::translate(mat4(1.0f), vec3(0.0f, 0.0f, 50.0f)), MAGENTA);
    EndBatch3d();

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 1.5f, 6.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.shading = ShadingModel::Phong;
    settings.gpuCulling = false;

    target.bind();
    target.setViewport();
    BeginRender3d(&batch, settings);
    EndRender3d();
    Framebuffer::BindDefault();

    const Render3dStats stats = GetLastRender3dStats();
    REQUIRE(stats.instances == 5);
    REQUIRE(stats.visible >= 4);
    REQUIRE(stats.culled >= 1);

    const Image image = target.readPixels();
    i32 bright = 0;
    for (i32 y = 0; y < 160; ++y) {
        for (i32 x = 0; x < 160; ++x) {
            const std::array<u8, 4> pixel = image.getPixel(x, y);
            const i32 diff = std::abs(static_cast<i32>(pixel[0]) - 77) +
                             std::abs(static_cast<i32>(pixel[1]) - 84) +
                             std::abs(static_cast<i32>(pixel[2]) - 94);
            if (diff > 30) ++bright;
        }
    }
    REQUIRE(bright > 100);
}

TEST_CASE("Render3d zeichnet jedes Mesh an seinem Index-Offset", "[gl][render3d]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    constexpr i32 size = 240;
    constexpr i32 halfWindow = 16;

    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 0.0f, 6.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.camera.fovYDegrees = 45.0f;
    settings.shading = ShadingModel::Phong;
    settings.shadows.mode = ShadowMode::None;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;

    const auto render = [&](Batch3d& batch) {
        target.bind();
        target.setViewport();
        BeginRender3d(&batch, settings);
        EndRender3d();
        Framebuffer::BindDefault();
        return target.readPixels();
    };

    // Die Hintergrundfarbe wird aus einer freien Ecke des Bildes genommen,
    // damit die Prüfung unabhängig von Clear-Farbe und Tonemapping ist.
    const auto maskOf = [&](const Image& image, const i32 centerX) {
        const auto base = image.getPixel(2, 2);
        std::vector<u8> mask;
        mask.reserve(static_cast<std::size_t>((halfWindow * 2 + 1) * (halfWindow * 2 + 1)));
        for (i32 y = size / 2 - halfWindow; y <= size / 2 + halfWindow; ++y) {
            for (i32 x = centerX - halfWindow; x <= centerX + halfWindow; ++x) {
                const auto pixel = image.getPixel(x, y);
                const i32 diff = std::abs(static_cast<i32>(pixel[0]) - base[0]) +
                                 std::abs(static_cast<i32>(pixel[1]) - base[1]) +
                                 std::abs(static_cast<i32>(pixel[2]) - base[2]);
                mask.push_back(diff > 60 ? 1 : 0);
            }
        }
        return mask;
    };

    // Halbe Sichtbreite in Weltkoordinaten bei z = 0.
    const f32 halfWidth = std::tan(glm::radians(45.0f) * 0.5f) * 6.0f;
    const auto centerX = [&](const f32 worldX) {
        return static_cast<i32>(static_cast<f32>(size) * 0.5f +
                                worldX / halfWidth * static_cast<f32>(size) * 0.5f);
    };

    constexpr std::array<f32, 3> positions = {-1.6f, 0.0f, 1.6f};

    const auto drawPrimitive = [](const i32 index, const vec3 position) {
        switch (index) {
            case 0:
                DrawCube(glm::translate(mat4(1.0f), position), Color{240, 80, 80, 255});
                break;
            case 1:
                DrawSphere(glm::translate(mat4(1.0f), position), Color{80, 240, 80, 255},
                           24, 12);
                break;
            default:
                DrawCone(glm::translate(mat4(1.0f), position), Color{80, 80, 240, 255}, 24);
                break;
        }
    };

    // Silhouette jedes Primitivs einzeln als Referenz.
    std::array<std::vector<u8>, 3> reference;
    for (i32 i = 0; i < 3; ++i) {
        Batch3d single;
        BeginBatch3d(&single);
        drawPrimitive(i, vec3(positions[i], 0.0f, 0.0f));
        EndBatch3d();
        const Image image = render(single);
        reference[i] = maskOf(image, centerX(positions[i]));
        REQUIRE(std::count(reference[i].begin(), reference[i].end(), 1) > 150);
    }

    Batch3d scene;
    BeginBatch3d(&scene);
    for (i32 i = 0; i < 3; ++i) drawPrimitive(i, vec3(positions[i], 0.0f, 0.0f));
    EndBatch3d();

    const Image image = render(scene);

    for (i32 i = 0; i < 3; ++i) {
        const std::vector<u8> mask = maskOf(image, centerX(positions[i]));
        const i32 expected = static_cast<i32>(std::count(reference[i].begin(),
                                                         reference[i].end(), 1));
        i32 hit = 0;
        i32 extra = 0;
        for (std::size_t p = 0; p < mask.size(); ++p) {
            if (mask[p] != 0 && reference[i][p] != 0) ++hit;
            if (mask[p] != 0 && reference[i][p] == 0) ++extra;
        }
        INFO("Primitiv " << i << ": erwartet " << expected << ", getroffen " << hit
                         << ", zusaetzlich " << extra);
        REQUIRE(hit >= expected * 4 / 5);
        REQUIRE(extra <= expected / 2 + 20);
    }
}

TEST_CASE("Render3d MSAA glaettet Kanten in Forward und Deferred", "[gl][render3d]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    constexpr i32 size = 192;

    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    // Konstante Emissive-Farbe: der Wuerfel hat keine Beleuchtungsgradienten,
    // damit nur die Silhouette weiche Kanten erzeugt.
    Material material;
    material.setAlbedo(Color{0, 0, 0, 255});
    material.setEmissive(Color{255, 255, 255, 255});
    material.setMetallic(0.0f);
    material.setRoughness(1.0f);

    Batch3d batch;
    BeginBatch3d(&batch);
    DrawCube(glm::translate(mat4(1.0f), vec3(0.0f)) *
                 glm::rotate(mat4(1.0f), glm::radians(30.0f), vec3(0.0f, 1.0f, 0.0f)) *
                 glm::rotate(mat4(1.0f), glm::radians(20.0f), vec3(1.0f, 0.0f, 0.0f)) *
                 glm::scale(mat4(1.0f), vec3(1.1f)),
             material);
    EndBatch3d();

    Render3dSettings settings;
    settings.camera.position = vec3(0.6f, 1.1f, 3.4f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.camera.fovYDegrees = 45.0f;
    settings.shading = ShadingModel::Phong;
    settings.shadows.mode = ShadowMode::None;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;
    settings.clearColor = Color{0, 0, 0, 255};
    settings.lightCount = 0;

    const auto render = [&](const RenderPath path, const SampleCount msaa) {
        settings.path = path;
        settings.msaaSamples = msaa;
        target.bind();
        target.setViewport();
        BeginRender3d(&batch, settings);
        EndRender3d();
        Framebuffer::BindDefault();
        return std::make_pair(target.readPixels(), GetLastRender3dStats().samples);
    };

    const auto [forwardOne, forwardOneSamples] = render(RenderPath::Forward, SampleCount::One);
    const auto [forwardFour, forwardFourSamples] =
        render(RenderPath::Forward, SampleCount::Four);
    const auto [deferredOne, deferredOneSamples] =
        render(RenderPath::Deferred, SampleCount::One);
    const auto [deferredFour, deferredFourSamples] =
        render(RenderPath::Deferred, SampleCount::Four);

    REQUIRE(forwardOneSamples == 1);
    REQUIRE(deferredOneSamples == 1);

    if (forwardFourSamples < 4 || deferredFourSamples < 4) {
        WARN("MSAA 4x wird von diesem Treiber nicht unterstuetzt.");
        return;
    }
    REQUIRE(forwardFourSamples == 4);
    REQUIRE(deferredFourSamples == 4);

    // Mischpixel: weder Hintergrund noch die volle Objektfarbe. Die
    // Objektfarbe wird in der Bildmitte gemessen.
    const auto intermediate = [&](const Image& image) {
        const auto center = image.getPixel(size / 2, size / 2);
        const i32 objectSum = center[0] + center[1] + center[2];
        i32 count = 0;
        for (i32 y = 0; y < size; ++y) {
            for (i32 x = 0; x < size; ++x) {
                const auto pixel = image.getPixel(x, y);
                const i32 sum = pixel[0] + pixel[1] + pixel[2];
                if (sum > objectSum / 10 && sum < objectSum * 9 / 10) ++count;
            }
        }
        return count;
    };

    const i32 forwardOneIntermediate = intermediate(forwardOne);
    const i32 forwardFourIntermediate = intermediate(forwardFour);
    const i32 deferredOneIntermediate = intermediate(deferredOne);
    const i32 deferredFourIntermediate = intermediate(deferredFour);

    INFO("Forward: Mischpixel 1x " << forwardOneIntermediate << ", 4x "
                                   << forwardFourIntermediate);
    INFO("Deferred: Mischpixel 1x " << deferredOneIntermediate << ", 4x "
                                    << deferredFourIntermediate);

    REQUIRE(forwardOneIntermediate < 40);
    REQUIRE(deferredOneIntermediate < 40);
    REQUIRE(forwardFourIntermediate > 100);
    REQUIRE(deferredFourIntermediate > 100);
    REQUIRE(forwardFourIntermediate > forwardOneIntermediate * 3 + 40);
    REQUIRE(deferredFourIntermediate > deferredOneIntermediate * 3 + 40);
}

TEST_CASE("Render3d Punktlicht-Schatten verdunkelt den Boden", "[gl][render3d]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    constexpr i32 size = 192;

    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    Batch3d batch;
    BeginBatch3d(&batch);
    DrawBox(vec3(0.0f, -0.05f, 0.0f), vec3(9.0f, 0.1f, 9.0f), Color{200, 200, 200, 255});
    DrawBox(vec3(0.0f, 0.6f, 0.0f), vec3(1.2f, 1.2f, 1.2f), Color{230, 120, 80, 255});
    EndBatch3d();

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 4.5f, 6.0f);
    settings.camera.target = vec3(0.0f, 0.2f, 0.0f);
    settings.shading = ShadingModel::Phong;
    settings.shadows.mode = ShadowMode::None;
    settings.shadowLight.intensity = 0.0f;
    settings.pointShadows.resolution = 512;
    settings.pointShadows.pcfKernel = 1;
    settings.pointShadows.depthBias = 0.0025f;
    settings.pointShadows.normalBias = 0.03f;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;
    settings.clearColor = Color{0, 0, 0, 255};

    settings.lightCount = 1;
    settings.lights[0].position = vec3(3.0f, 2.5f, 0.0f);
    settings.lights[0].color = vec3(1.0f, 1.0f, 1.0f);
    settings.lights[0].intensity = 25.0f;
    settings.lights[0].range = 10.0f;
    settings.lights[0].direction = glm::normalize(vec3(-3.0f, -2.5f, 0.0f));
    settings.lights[0].innerConeDegrees = 40.0f;
    settings.lights[0].outerConeDegrees = 50.0f;

    const auto render = [&](const bool shadows) {
        settings.pointShadows.enabled = shadows;
        target.bind();
        target.setViewport();
        BeginRender3d(&batch, settings);
        EndRender3d();
        Framebuffer::BindDefault();
        return target.readPixels();
    };

    const auto luminance = [](const Image& image, const i32 x, const i32 y) {
        const auto pixel = image.getPixel(x, y);
        return static_cast<i32>(pixel[0]) + pixel[1] + pixel[2];
    };

    for (const LightType type : {LightType::Point, LightType::Spot}) {
        settings.lights[0].type = type;

        const Image without = render(false);
        REQUIRE(GetLastRender3dStats().pointShadows == 0);

        const Image with = render(true);
        REQUIRE(GetLastRender3dStats().pointShadows == 1);

        i32 darkened = 0;
        for (i32 y = 0; y < size; ++y) {
            for (i32 x = 0; x < size; ++x) {
                if (luminance(without, x, y) - luminance(with, x, y) > 60) ++darkened;
            }
        }

        INFO("Lichttyp " << static_cast<int>(type) << ", verdunkelte Pixel: " << darkened);
        REQUIRE(darkened > 200);

        settings.pointShadows.strength = 0.0f;
        const Image faded = render(true);
        i32 fadedDarkened = 0;
        for (i32 y = 0; y < size; ++y) {
            for (i32 x = 0; x < size; ++x) {
                if (luminance(without, x, y) - luminance(faded, x, y) > 60) ++fadedDarkened;
            }
        }
        REQUIRE(fadedDarkened < 10);
        settings.pointShadows.strength = 1.0f;
    }
}

TEST_CASE("Render3d castsShadow steuert den Schattenwurf", "[gl][render3d]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    constexpr i32 size = 192;

    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    Material glow;
    glow.setAlbedo(Color{0, 0, 0, 255});
    glow.setEmissive(Color{255, 255, 255, 255});
    glow.setMetallic(0.0f);
    glow.setRoughness(1.0f);

    Batch3d batch;
    BeginBatch3d(&batch);
    DrawBox(vec3(0.0f, -0.05f, 0.0f), vec3(9.0f, 0.1f, 9.0f), Color{200, 200, 200, 255});
    glow.setCastsShadow(false);
    DrawBox(vec3(0.0f, 1.8f, 0.0f), vec3(3.0f, 0.2f, 3.0f), glow);
    EndBatch3d();

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 5.5f, 5.5f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.shading = ShadingModel::Phong;
    settings.shadows.mode = ShadowMode::None;
    settings.shadowLight.intensity = 0.0f;
    settings.pointShadows.enabled = true;
    settings.pointShadows.resolution = 256;
    settings.pointShadows.pcfKernel = 1;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;
    settings.clearColor = Color{0, 0, 0, 255};

    settings.lightCount = 1;
    settings.lights[0].type = LightType::Point;
    settings.lights[0].position = vec3(0.0f, 3.0f, 0.0f);
    settings.lights[0].color = vec3(1.0f);
    settings.lights[0].intensity = 30.0f;
    settings.lights[0].range = 9.0f;

    const auto render = [&]() {
        target.bind();
        target.setViewport();
        BeginRender3d(&batch, settings);
        EndRender3d();
        Framebuffer::BindDefault();
        return target.readPixels();
    };

    // Warmlauf, damit der erste Frame nicht in die Messung einfließt.
    render();
    const Image open = render();

    glow.setCastsShadow(true);
    const Image blocked = render();

    const auto luminance = [](const Image& image, const i32 x, const i32 y) {
        const auto pixel = image.getPixel(x, y);
        return static_cast<i32>(pixel[0]) + pixel[1] + pixel[2];
    };

    i32 darkened = 0;
    for (i32 y = size / 2; y < size; ++y) {
        for (i32 x = 0; x < size; ++x) {
            if (luminance(open, x, y) - luminance(blocked, x, y) > 100) ++darkened;
        }
    }

    INFO("Durch das Material verdunkelte Pixel: " << darkened);
    REQUIRE(darkened > 1500);
}

TEST_CASE("Render3d rendert mehrere Batches in einem Frame", "[gl][render3d]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    constexpr i32 size = 240;

    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    // Caster und Empfaenger liegen in getrennten Batches.
    Batch3d groundBatch;
    BeginBatch3d(&groundBatch);
    DrawBox(vec3(0.0f, -0.05f, 0.0f), vec3(7.0f, 0.1f, 7.0f), Color{200, 200, 200, 255});
    EndBatch3d();

    Batch3d casterBatch;
    BeginBatch3d(&casterBatch);
    DrawBox(vec3(0.0f, 0.7f, 0.0f), vec3(1.4f, 1.4f, 1.4f), Color{230, 120, 80, 255});
    EndBatch3d();

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 5.0f, 6.0f);
    settings.camera.target = vec3(0.0f, 0.2f, 0.0f);
    settings.camera.fovYDegrees = 45.0f;
    settings.shading = ShadingModel::Phong;
    settings.shadowLight.direction = vec3(3.0f, -2.5f, 0.0f);
    settings.shadowLight.intensity = 2.5f;
    settings.lightCount = 0;
    settings.pointShadows.enabled = false;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;
    settings.clearColor = Color{0, 0, 0, 255};
    settings.shadows.pcfKernel = 3;
    settings.shadows.depthBias = 0.05f;
    settings.shadows.normalBias = 0.03f;

    const auto render = [&](const ShadowMode mode) {
        settings.shadows.mode = mode;
        target.bind();
        target.setViewport();
        BeginFrame3d(settings);
        SubmitBatch3d(groundBatch);
        SubmitBatch3d(casterBatch);
        EndFrame3d();
        Framebuffer::BindDefault();
        return target.readPixels();
    };

    const Image without = render(ShadowMode::None);
    const Render3dStats withoutStats = GetLastRender3dStats();
    REQUIRE(withoutStats.instances == 2);
    REQUIRE(withoutStats.visible == 2);

    const Image with = render(ShadowMode::Simple);
    const Render3dStats withStats = GetLastRender3dStats();
    REQUIRE(withStats.instances == 2);
    REQUIRE(withStats.shadowCascades == 1);

    const auto luminance = [](const Image& image, const i32 x, const i32 y) {
        const auto pixel = image.getPixel(x, y);
        return static_cast<i32>(pixel[0]) + pixel[1] + pixel[2];
    };

    const auto darkenedPixels = [&](const Image& a, const Image& b) {
        i32 count = 0;
        for (i32 y = 0; y < size; ++y) {
            for (i32 x = 0; x < size; ++x) {
                if (luminance(a, x, y) - luminance(b, x, y) > 60) ++count;
            }
        }
        return count;
    };

    const i32 darkened = darkenedPixels(without, with);
    INFO("Verdunkelte Pixel: " << darkened);
    REQUIRE(darkened > 200);

    // Der Schatten muss am Wuerfel anliegen. Ein zu grosser, auf den ganzen
    // maxDistance-Kegel bezogener Tiefen-Bias schiebt den Schatten von der
    // Basis weg (Peter-Panning). Das Licht kommt aus (3,-2.5,0), der Schatten
    // faellt also nach +X; (1.05, 0, 0) liegt knapp neben der Wuerfelbasis.
    const mat4 viewProjection =
        settings.camera.projectionMatrix(1.0f) * settings.camera.viewMatrix();
    const vec4 clip = viewProjection * vec4(1.05f, 0.0f, 0.0f, 1.0f);
    REQUIRE(clip.w > 0.0f);
    const vec2 ndc(clip.x / clip.w, clip.y / clip.w);
    const i32 contactX = static_cast<i32>((ndc.x * 0.5f + 0.5f) * static_cast<f32>(size - 1));
    const i32 contactY = static_cast<i32>((ndc.y * 0.5f + 0.5f) * static_cast<f32>(size - 1));

    i32 contactPixels = 0;
    i32 contactDarkened = 0;
    for (i32 dy = -4; dy <= 4; ++dy) {
        for (i32 dx = -4; dx <= 4; ++dx) {
            const i32 px = contactX + dx;
            const i32 py = contactY + dy;
            if (px < 0 || py < 0 || px >= size || py >= size) continue;
            ++contactPixels;
            if (luminance(without, px, py) - luminance(with, px, py) > 40) {
                ++contactDarkened;
            }
        }
    }
    INFO("Kontaktschatten: " << contactDarkened << " von " << contactPixels
                             << " Pixeln um (" << contactX << ", " << contactY << ")");
    REQUIRE(contactPixels > 40);
    REQUIRE(contactDarkened > contactPixels / 2);

    // Shadow-Strength 0 blendet die Schatten komplett aus (Sonnenuntergang).
    settings.shadows.strength = 0.0f;
    const Image faded = render(ShadowMode::Simple);
    const i32 fadedDarkened = darkenedPixels(without, faded);
    INFO("Verdunkelte Pixel bei Strength 0: " << fadedDarkened);
    REQUIRE(fadedDarkened < 10);
    settings.shadows.strength = 1.0f;
}

TEST_CASE("Render3d Mesh-Pool vertraegt kurzlebige Meshes", "[gl][render3d]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    constexpr i32 size = 96;
    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 0.0f, 3.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.shading = ShadingModel::Flat;
    settings.shadows.mode = ShadowMode::None;
    settings.pointShadows.enabled = false;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;

    const auto makeMesh = [] {
        Mesh mesh;
        MeshVertex a;
        MeshVertex b;
        MeshVertex c;
        a.setPosition(vec3(-0.6f, -0.6f, 0.0f));
        b.setPosition(vec3(0.6f, -0.6f, 0.0f));
        c.setPosition(vec3(0.0f, 0.6f, 0.0f));
        a.setNormal(vec3(0.0f, 0.0f, 1.0f));
        b.setNormal(vec3(0.0f, 0.0f, 1.0f));
        c.setNormal(vec3(0.0f, 0.0f, 1.0f));
        mesh.setVertices({a, b, c});
        mesh.setIndices({0, 1, 2});
        return mesh;
    };

    // Jede Runde besitzt ein neues Mesh, das nach dem Rendern zerstoert wird.
    // Der Pool darf danach keine Zeiger auf das alte Mesh mehr halten.
    for (i32 iteration = 0; iteration < 4; ++iteration) {
        auto mesh = std::make_unique<Mesh>(makeMesh());

        Batch3d batch;
        BeginBatch3d(&batch);
        DrawMesh(*mesh, mat4(1.0f));
        EndBatch3d();

        target.bind();
        target.setViewport();
        BeginRender3d(&batch, settings);
        EndRender3d();
        Framebuffer::BindDefault();

        REQUIRE(GetLastRender3dStats().instances == 1);
        mesh.reset();
    }
}

TEST_CASE("Render3d Material-Cache erkennt neue Materialien an derselben Adresse",
          "[gl][render3d]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    constexpr i32 size = 96;
    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(size, size, options);
    REQUIRE(target.isComplete());

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 0.0f, 3.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.shading = ShadingModel::Phong;
    settings.shadows.mode = ShadowMode::None;
    settings.pointShadows.enabled = false;
    settings.shadowLight.direction = vec3(0.0f, 0.0f, -1.0f);
    settings.shadowLight.intensity = 1.5f;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;

    // std::optional legt beide Materialien an derselben Adresse an.
    std::optional<Material> material;

    const auto render = [&](const Color color) {
        material.emplace();
        material->setAlbedo(color);
        material->setMetallic(0.0f);
        material->setRoughness(0.8f);

        Batch3d batch;
        BeginBatch3d(&batch);
        DrawCube(mat4(1.0f), *material);
        EndBatch3d();

        target.bind();
        target.setViewport();
        BeginRender3d(&batch, settings);
        EndRender3d();
        Framebuffer::BindDefault();
        return target.readPixels();
    };

    const Image red = render(Color{255, 30, 30, 255});
    material.reset();
    const Image blue = render(Color{30, 30, 255, 255});

    const std::array<u8, 4> redPixel = red.getPixel(size / 2, size / 2);
    const std::array<u8, 4> bluePixel = blue.getPixel(size / 2, size / 2);

    INFO("Rot: " << static_cast<int>(redPixel[0]) << "," << static_cast<int>(redPixel[1])
                 << "," << static_cast<int>(redPixel[2]));
    INFO("Blau: " << static_cast<int>(bluePixel[0]) << "," << static_cast<int>(bluePixel[1])
                  << "," << static_cast<int>(bluePixel[2]));
    REQUIRE(redPixel[0] > redPixel[2]);
    REQUIRE(bluePixel[2] > bluePixel[0]);
}

TEST_CASE("Render3d Primitive erzeugen gueltige Meshes", "[render3d][primitives]") {
    Batch3d batch;
    BeginBatch3d(&batch);
    DrawSphere(mat4(1.0f), WHITE, 16, 8);
    DrawTorus(mat4(1.0f), WHITE, 16, 8);
    DrawKnot(mat4(1.0f), WHITE, 32, 8);
    DrawPyramid(mat4(1.0f), WHITE);
    EndBatch3d();

    REQUIRE(batch.getInstanceCount() == 4);
}

TEST_CASE("glDrawElementsIndirect funktioniert im Testkontext", "[gl][render3d-indirect]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    Framebuffer target(64, 64);
    target.bind();
    target.setViewport();
    target.clear(Color(0, 0, 0, 255));

    const std::string_view vertexSource = R"(
layout(location = 0) in vec2 aPosition;
void main() { gl_Position = vec4(aPosition + vec2(float(gl_InstanceID) * 0.0), 0.0, 1.0); }
)";
    const std::string_view fragmentSource = R"(
out vec4 fragColor;
void main() { fragColor = vec4(1.0, 0.0, 0.0, 1.0); }
)";

    std::vector<StageSource> stages;
    StageSource vertexStage;
    vertexStage.stage = ShaderStage::Vertex;
    vertexStage.source = std::string(vertexSource);
    StageSource fragmentStage;
    fragmentStage.stage = ShaderStage::Fragment;
    fragmentStage.source = std::string(fragmentSource);
    stages.push_back(std::move(vertexStage));
    stages.push_back(std::move(fragmentStage));

    Shader program = Shader::FromSources(std::move(stages));
    REQUIRE(program.isValid());

    const f32 vertices[] = {-1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f};
    const u32 indices[] = {0, 1, 2};

    u32 vao = 0, vbo = 0, ebo = 0, indirect = 0;
    gl::glCreateVertexArrays(1, &vao);
    gl::glCreateBuffers(1, &vbo);
    gl::glCreateBuffers(1, &ebo);
    gl::glCreateBuffers(1, &indirect);

    gl::glNamedBufferData(vbo, sizeof(vertices), vertices, GL_STATIC_DRAW);
    gl::glNamedBufferData(ebo, sizeof(indices), indices, GL_STATIC_DRAW);

    gl::glVertexArrayVertexBuffer(vao, 0, vbo, 0, sizeof(f32) * 2);
    gl::glVertexArrayElementBuffer(vao, ebo);
    gl::glEnableVertexArrayAttrib(vao, 0);
    gl::glVertexArrayAttribFormat(vao, 0, 2, GL_FLOAT, GL_FALSE, 0);
    gl::glVertexArrayAttribBinding(vao, 0, 0);

    struct Command { u32 count; u32 instanceCount; u32 firstIndex; i32 baseVertex; u32 baseInstance; };
    const Command command{3, 1, 0, 0, 0};
    gl::glNamedBufferData(indirect, sizeof(command), &command, GL_STATIC_DRAW);

    program.use();
    gl::glBindVertexArray(vao);
    gl::glBindBuffer(GL_DRAW_INDIRECT_BUFFER, indirect);
    gl::glDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, nullptr);
    gl::glBindVertexArray(0);

    Framebuffer::BindDefault();

    const Image image = target.readPixels();
    const std::array<u8, 4> pixel = image.getPixel(32, 32);
    REQUIRE(pixel[0] > 200);
}

TEST_CASE("Render3d Schatten und Bindless-Pfad", "[gl][render3d]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer noShadow(160, 160, options);
    Framebuffer shadowed(160, 160, options);

    Batch3d batch;
    BeginBatch3d(&batch);
    DrawBox(vec3(0.0f, -0.55f, 0.0f), vec3(4.0f, 0.1f, 4.0f), Color{180, 180, 180, 255});
    DrawCube(glm::translate(mat4(1.0f), vec3(0.0f, 0.2f, 0.0f)),
             Color{250, 180, 80, 255});
    EndBatch3d();

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 4.0f, 4.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.shading = ShadingModel::Phong;
    settings.shadows.mode = ShadowMode::None;
    settings.shadowLight.direction = vec3(0.4f, -1.0f, 0.3f);
    settings.gpuCulling = false;

    noShadow.bind();
    noShadow.setViewport();
    BeginRender3d(&batch, settings);
    EndRender3d();
    Framebuffer::BindDefault();

    settings.shadows.mode = ShadowMode::Simple;
    shadowed.bind();
    shadowed.setViewport();
    BeginRender3d(&batch, settings);
    EndRender3d();
    Framebuffer::BindDefault();

    REQUIRE(GetLastRender3dStats().shadowCascades == 1);

    const Image noShadowImage = noShadow.readPixels();
    const Image shadowImage = shadowed.readPixels();

    i32 darker = 0;
    for (i32 y = 0; y < 160; ++y) {
        for (i32 x = 0; x < 160; ++x) {
            const std::array<u8, 4> a = noShadowImage.getPixel(x, y);
            const std::array<u8, 4> b = shadowImage.getPixel(x, y);
            const i32 sumA = a[0] + a[1] + a[2];
            const i32 sumB = b[0] + b[1] + b[2];
            if (sumA - sumB > 20) ++darker;
        }
    }
    REQUIRE(darker > 10);

    settings.shadows.mode = ShadowMode::Cascaded;
    shadowed.bind();
    shadowed.setViewport();
    BeginRender3d(&batch, settings);
    EndRender3d();
    Framebuffer::BindDefault();
    REQUIRE(GetLastRender3dStats().shadowCascades == 4);

    // Bindless-Texturpfad muss dieselbe Szene sichtbar rendern.
    settings.shadows.mode = ShadowMode::None;
    settings.bindlessTextures = true;
    noShadow.bind();
    noShadow.setViewport();
    BeginRender3d(&batch, settings);
    EndRender3d();
    Framebuffer::BindDefault();

    const Image bindlessImage = noShadow.readPixels();
    i32 bindlessLit = 0;
    for (i32 y = 0; y < 160; ++y) {
        for (i32 x = 0; x < 160; ++x) {
            const std::array<u8, 4> pixel = bindlessImage.getPixel(x, y);
            if ((pixel[0] + pixel[1] + pixel[2]) > 300) ++bindlessLit;
        }
    }
    REQUIRE(bindlessLit > 10);
}

TEST_CASE("Render3d DrawPlane und Font3d-Text", "[gl][render3d]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    const std::filesystem::path fontPath = FindSystemFont();
    if (fontPath.empty()) {
        SKIP("Keine Systemschrift gefunden.");
    }

    Font3d font;
    try {
        font = Font3d::FromFile(fontPath);
    } catch (const std::exception&) {
        SKIP("Font3d konnte nicht geladen werden.");
    }
    REQUIRE(font.isValid());

    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(160, 160, options);

    Batch3d batch;
    BeginBatch3d(&batch);
    DrawPlane(glm::translate(mat4(1.0f), vec3(0.0f, 0.0f, -1.0f)) *
                  glm::rotate(mat4(1.0f), glm::radians(90.0f), vec3(1.0f, 0.0f, 0.0f)) *
                  glm::scale(mat4(1.0f), vec3(4.0f, 4.0f, 1.0f)),
              Color{40, 90, 220, 255});
    Material textMaterial;
    textMaterial.setAlbedo(Color{255, 255, 255, 255});
    textMaterial.setEmissive(Color{255, 255, 255, 255});
    textMaterial.setMetallic(0.0f);
    textMaterial.setRoughness(1.0f);

    DrawText(font, "3D", vec3(-0.5f, -0.3f, 0.0f), 0.8f, 0.1f, textMaterial);
    EndBatch3d();

    REQUIRE(batch.getInstanceCount() == 2);

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 0.0f, 5.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.camera.fovYDegrees = 45.0f;
    settings.shading = ShadingModel::Phong;
    settings.shadows.mode = ShadowMode::None;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;

    target.bind();
    target.setViewport();
    BeginRender3d(&batch, settings);
    EndRender3d();
    Framebuffer::BindDefault();

    const Image image = target.readPixels();

    i32 bluePixels = 0;
    i32 whitePixels = 0;
    for (i32 y = 0; y < 160; ++y) {
        for (i32 x = 0; x < 160; ++x) {
            const std::array<u8, 4> pixel = image.getPixel(x, y);
            if (pixel[2] > 80 && pixel[2] > pixel[0] + 30) ++bluePixels;
            if (pixel[0] > 140 && pixel[1] > 140 && pixel[2] > 140 &&
                std::abs(pixel[0] - pixel[2]) < 40) ++whitePixels;
        }
    }

    REQUIRE(bluePixels > 1000);
    REQUIRE(whitePixels > 20);
}

TEST_CASE("Torus und Knoten sind geschlossen", "[render3d][primitives]") {
    const auto checkClosed = [](const Mesh& mesh) {
        std::map<std::pair<u32, u32>, i32> edges;
        for (std::size_t i = 0; i + 2 < mesh.getIndices().size(); i += 3) {
            const u32 a = mesh.getIndices()[i];
            const u32 b = mesh.getIndices()[i + 1];
            const u32 c = mesh.getIndices()[i + 2];
            const auto add = [&edges](const u32 x, const u32 y) {
                edges[{std::min(x, y), std::max(x, y)}] += 1;
            };
            add(a, b);
            add(b, c);
            add(c, a);
        }
        for (const auto& [edge, count] : edges) {
            REQUIRE(count == 2);
        }
        REQUIRE_FALSE(edges.empty());
    };

    checkClosed(detail::GetPrimitiveMesh(
        {detail::PrimitiveType::Torus, 48, 20, 0, 0}));
    checkClosed(detail::GetPrimitiveMesh(
        {detail::PrimitiveType::Knot, 64, 12, 2, 3}));
}

TEST_CASE("Render3d einfache Boden-Cube-Schatten-Szene", "[gl][render3d]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer noShadow(320, 240, options);
    Framebuffer shadowed(320, 240, options);

    Batch3d batch;
    BeginBatch3d(&batch);
    DrawBox(vec3(0.0f, -0.05f, 0.0f), vec3(12.0f, 0.1f, 12.0f),
            Color{120, 130, 140, 255});
    DrawBox(vec3(0.0f, 0.76f, 0.0f), vec3(1.5f, 1.5f, 1.5f), Color{230, 130, 70, 255});
    EndBatch3d();

    Render3dSettings settings;
    settings.camera.position = vec3(3.5f, 3.0f, 5.5f);
    settings.camera.target = vec3(0.0f, 0.7f, 0.0f);
    settings.camera.fovYDegrees = 45.0f;
    settings.shading = ShadingModel::Phong;
    settings.shadows.mode = ShadowMode::None;
    settings.shadowLight.direction = vec3(0.5f, -1.0f, 0.3f);
    settings.shadowLight.intensity = 2.4f;
    settings.shadows.depthBias = 0.05f;
    settings.shadows.normalBias = 0.03f;
    settings.shadows.pcfKernel = 5;
    settings.lightCount = 0;
    settings.gpuCulling = true;
    settings.gpuCullingThreshold = 0;
    settings.bindlessTextures = true;
    settings.clearColor = Color{18, 22, 30, 255};
    settings.exposure = 1.15f;

    noShadow.bind();
    noShadow.setViewport();
    BeginRender3d(&batch, settings);
    EndRender3d();
    Framebuffer::BindDefault();

    settings.shadows.mode = ShadowMode::Simple;
    shadowed.bind();
    shadowed.setViewport();
    BeginRender3d(&batch, settings);
    EndRender3d();
    Framebuffer::BindDefault();

    const Image a = noShadow.readPixels();
    const Image b = shadowed.readPixels();

    const std::array<u8, 4> background = a.getPixel(0, 0);
    i32 visible = 0;
    i32 darker = 0;
    for (i32 y = 0; y < 240; ++y) {
        for (i32 x = 0; x < 320; ++x) {
            const std::array<u8, 4> pa = a.getPixel(x, y);
            const std::array<u8, 4> pb = b.getPixel(x, y);
            const i32 diff = std::abs(static_cast<i32>(pa[0]) - background[0]) +
                             std::abs(static_cast<i32>(pa[1]) - background[1]) +
                             std::abs(static_cast<i32>(pa[2]) - background[2]);
            if (diff > 30) ++visible;

            const i32 sumA = pa[0] + pa[1] + pa[2];
            const i32 sumB = pb[0] + pb[1] + pb[2];
            if (sumA - sumB > 15) ++darker;
        }
    }

    REQUIRE(visible > 1000);
    REQUIRE(darker > 20);
    REQUIRE(GetLastRender3dStats().shadowCascades == 1);
}

TEST_CASE("Wuerfel-Primitiv ist geschlossen", "[render3d][primitives]") {
    const Mesh& cube =
        detail::GetPrimitiveMesh({detail::PrimitiveType::Cube, 0, 0, 0, 0});
    REQUIRE(cube.getVertices().size() == 24);
    REQUIRE(cube.getIndices().size() == 36);

    // Flächen haben getrennte Vertices (harte Normalen); für die topologische
    // Prüfung werden sie über ihre Position verschweißt.
    std::map<std::tuple<f32, f32, f32>, u32> welded;
    std::vector<u32> remap(cube.getVertices().size(), 0);
    for (std::size_t i = 0; i < cube.getVertices().size(); ++i) {
        const vec3& p = cube.getVertices()[i].getPosition();
        const auto key = std::make_tuple(p.x, p.y, p.z);
        const auto found = welded.find(key);
        if (found == welded.end()) {
            const u32 index = static_cast<u32>(welded.size());
            welded.emplace(key, index);
            remap[i] = index;
        } else {
            remap[i] = found->second;
        }
    }

    std::map<std::pair<u32, u32>, i32> edges;
    for (std::size_t i = 0; i + 2 < cube.getIndices().size(); i += 3) {
        const u32 a = remap[cube.getIndices()[i]];
        const u32 b = remap[cube.getIndices()[i + 1]];
        const u32 c = remap[cube.getIndices()[i + 2]];
        const auto add = [&edges](const u32 x, const u32 y) {
            edges[{std::min(x, y), std::max(x, y)}] += 1;
        };
        add(a, b);
        add(b, c);
        add(c, a);
    }
    REQUIRE(welded.size() == 8);
    REQUIRE(edges.size() == 18);
    for (const auto& [edge, count] : edges) REQUIRE(count == 2);
}

TEST_CASE("Render3d buendelt gleiche Meshes in einen Instanz-Draw", "[gl][render3d][instancing]") {
    if (std::getenv("DISPLAY") == nullptr) {
        SKIP("DISPLAY ist nicht gesetzt.");
    }

    Render3dTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfügbar.");
    }

    FramebufferOptions options;
    options.isDepth = true;
    Framebuffer target(128, 128, options);
    REQUIRE(target.isComplete());

    Batch3d batch;
    BeginBatch3d(&batch);
    for (i32 z = 0; z < 10; ++z) {
        for (i32 x = 0; x < 10; ++x) {
            DrawCube(glm::translate(mat4(1.0f),
                                    vec3(static_cast<f32>(x) * 1.2f - 5.4f, 0.0f,
                                         static_cast<f32>(z) * 1.2f - 5.4f)),
                     Color{200, 120, 60, 255});
        }
    }
    EndBatch3d();

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 8.0f, 16.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.camera.fovYDegrees = 55.0f;
    settings.path = RenderPath::Forward;
    settings.shadows.mode = ShadowMode::None;
    settings.frustumCulling = false;
    settings.gpuCulling = false;
    settings.bindlessTextures = false;

    target.bind();
    target.setViewport();
    BeginRender3d(&batch, settings);
    EndRender3d();
    Framebuffer::BindDefault();

    const Render3dStats stats = GetLastRender3dStats();
    REQUIRE(stats.instances == 100);
    REQUIRE(stats.visible == 100);
    // Ein Gruppe fuer alle gleichen Wuerfel -> ein indirekter Instanz-Draw.
    REQUIRE(stats.drawCalls == 1);
}
