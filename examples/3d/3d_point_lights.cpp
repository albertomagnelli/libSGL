// ─────────────────────────────────────────────────────────────────────────────
// 3d_point_lights – acht farbige Punktlichter ohne Directional Light
//
// Ein Ring aus acht Punktlichtern beleuchtet eine Kugel und den Boden. Der
// Directional-Light-Anteil ist deaktiviert; jedes Punktlicht wirft einen
// Cube-Schatten auf Boden und Kugel.
//
//   ./sgl_example_3d_point_lights
//   ./sgl_example_3d_point_lights --frame /tmp/point_lights.png
//   ./sgl_example_3d_point_lights --deferred --msaa 4 --frame /tmp/pl.png
//
//   T : Punktlicht-Schatten an/aus
//   M : MSAA 1x/2x/4x/8x
//   P : Forward/Deferred
//   1/2/3 : Flat/Phong/PBR
//   Esc : beenden
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/sgl.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

using namespace sgl;
using namespace gl;

namespace {

constexpr u32 kLightCount = 8;
constexpr f32 kRingRadius = 2.7f;
constexpr f32 kLightHeight = 2.9f;

SampleCount NextSampleCount(const SampleCount current) {
    switch (current) {
        case SampleCount::One: return SampleCount::Two;
        case SampleCount::Two: return SampleCount::Four;
        case SampleCount::Four: return SampleCount::Eight;
        default: return SampleCount::One;
    }
}

SampleCount SampleCountFromInt(const i32 value) {
    switch (value) {
        case 8: return SampleCount::Eight;
        case 4: return SampleCount::Four;
        case 2: return SampleCount::Two;
        default: return SampleCount::One;
    }
}

vec3 ToVec3(const Color& color) {
    return {color.r / 255.0f, color.g / 255.0f, color.b / 255.0f};
}

struct LightSetup {
    std::array<vec3, kLightCount>  positions{};
    std::array<Color, kLightCount> colors{};
};

LightSetup MakeLights() {
    LightSetup setup;
    for (u32 i = 0; i < kLightCount; ++i) {
        const f32 angle = glm::radians(360.0f * static_cast<f32>(i) /
                                       static_cast<f32>(kLightCount));
        setup.positions[i] =
            vec3(std::cos(angle) * kRingRadius, kLightHeight, std::sin(angle) * kRingRadius);
        setup.colors[i] =
            FromHsv(Hsv{static_cast<f32>(i) * (360.0f / static_cast<f32>(kLightCount)), 0.9f,
                        1.0f});
    }
    return setup;
}

void BuildScene(Batch3d& batch, const LightSetup& lights,
                std::array<Material, kLightCount>& bulbs) {
    BeginBatch3d(&batch);

    // Dunkler Boden, damit die farbigen Lichtkreise gut sichtbar sind.
    DrawBox(vec3(0.0f, -0.05f, 0.0f), vec3(14.0f, 0.1f, 14.0f),
            Color{58, 62, 72, 255});

    // Zentrale Kugel als Empfänger der acht Farben.
    DrawSphere(glm::translate(mat4(1.0f), vec3(0.0f, 1.35f, 0.0f)) *
                   glm::scale(mat4(1.0f), vec3(0.9f)),
               Color{170, 172, 180, 255}, 48, 24);

    // Sichtbare Lichtquellen: rein emissive Kugeln in der jeweiligen Farbe.
    for (u32 i = 0; i < kLightCount; ++i) {
        bulbs[i].setAlbedo(Color{0, 0, 0, 255});
        bulbs[i].setEmissive(lights.colors[i]);
        bulbs[i].setEmissiveStrength(1.0f);
        bulbs[i].setMetallic(0.0f);
        bulbs[i].setRoughness(1.0f);
        // Die Glühbirne sitzt im Lichtzentrum und würde die eigene Cube-Map
        // komplett verdecken.
        bulbs[i].setCastsShadow(false);

        DrawSphere(glm::translate(mat4(1.0f), lights.positions[i]) *
                       glm::scale(mat4(1.0f), vec3(0.14f)),
                   bulbs[i]);
    }

    EndBatch3d();
}

Render3dSettings MakeSettings(const LightSetup& lights, const SampleCount msaa,
                              const RenderPath path, const bool pointShadows,
                              const u32 shadowResolution) {
    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 4.2f, 8.8f);
    settings.camera.target = vec3(0.0f, 1.0f, 0.0f);
    settings.camera.fovYDegrees = 45.0f;
    settings.shading = ShadingModel::Pbr;
    settings.path = path;

    // Kein Directional Light: die Beleuchtung kommt ausschließlich aus den
    // acht Punktlichtern. Schatten laufen über Cube-Maps pro Licht.
    settings.shadows.mode = ShadowMode::None;
    settings.shadowLight.intensity = 0.0f;
    settings.pointShadows.enabled = pointShadows;
    settings.pointShadows.resolution = shadowResolution;
    settings.pointShadows.pcfKernel = 3;
    settings.pointShadows.depthBias = 0.0025f;
    settings.pointShadows.normalBias = 0.03f;

    settings.lightCount = kLightCount;
    for (u32 i = 0; i < kLightCount; ++i) {
        Light3d& light = settings.lights[i];
        light.type = LightType::Point;
        light.position = lights.positions[i];
        light.color = ToVec3(lights.colors[i]);
        light.intensity = 8.0f;
        light.range = 7.5f;
    }

    settings.exposure = 1.2f;
    settings.clearColor = Color{14, 16, 22, 255};
    settings.gpuCulling = true;
    settings.bindlessTextures = true;
    settings.msaaSamples = msaa;
    return settings;
}

void RenderScene(Batch3d& batch, const Render3dSettings& settings, Batch2d& ui,
                 const char* status) {
    BeginRender3d(&batch, settings);
    EndRender3d();

    BeginBatch2d(&ui);
    DrawText(status, vec2(18.0f, 18.0f), 20.0f, WHITE);
    EndBatch2d();
    BeginRender2d(&ui);
    EndRender2d();
}

}  // namespace

auto main(int argc, char** argv) -> i32 {
    std::filesystem::path framePath;
    SampleCount msaa = SampleCount::Four;
    bool deferred = false;
    bool pointShadows = true;
    u32 shadowResolution = 512;
    for (i32 i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frame") == 0 && i + 1 < argc) {
            framePath = argv[++i];
        } else if (std::strcmp(argv[i], "--msaa") == 0 && i + 1 < argc) {
            msaa = SampleCountFromInt(std::atoi(argv[++i]));
        } else if (std::strcmp(argv[i], "--deferred") == 0) {
            deferred = true;
        } else if (std::strcmp(argv[i], "--no-shadows") == 0) {
            pointShadows = false;
        } else if (std::strcmp(argv[i], "--shadow-res") == 0 && i + 1 < argc) {
            shadowResolution = static_cast<u32>(std::max(std::atoi(argv[++i]), 64));
        }
    }

    std::unique_ptr<Window> window;
    if (!framePath.empty()) {
        WindowHints hints;
        hints.width = 1280;
        hints.height = 720;
        hints.title = "sgl 3D Point Lights";
        hints.visible = false;
        hints.contextVersionMajor = 4;
        hints.contextVersionMinor = 6;
        hints.contextProfile = ContextProfile::Core;
        auto created = InitWindow(hints);
        if (!created) {
            std::fprintf(stderr, "Fenster: %s\n", created.error().message.c_str());
            return 1;
        }
        window = std::move(*created);
    } else {
        window = CreateWindow(1280, 720, "sgl 3D Point Lights").value();
    }

    glClearColor(0.06f, 0.07f, 0.09f, 1.0f);

    const LightSetup lights = MakeLights();
    std::array<Material, kLightCount> bulbs;

    Batch3d batch;
    BuildScene(batch, lights, bulbs);

    Batch2d ui;
    i32 shading = 2;
    RenderPath path = deferred ? RenderPath::Deferred : RenderPath::Forward;

    const auto updateStatus = [&]() {
        static char status[192] = {};
        std::snprintf(status, sizeof(status),
                      "Shading %s  |  %s  |  %u Punktlichter  |  Schatten %s  |  MSAA %s",
                      shading == 0 ? "Flat" : shading == 1 ? "Phong" : "PBR",
                      path == RenderPath::Deferred ? "Deferred" : "Forward", kLightCount,
                      pointShadows ? "an" : "aus", ToString(msaa));
        return status;
    };

    if (!framePath.empty()) {
        const Render3dSettings settings =
            MakeSettings(lights, msaa, path, pointShadows, shadowResolution);

        FramebufferOptions options;
        options.isDepth = true;
        Framebuffer target(1280, 720, options);

        target.bind();
        target.setViewport();
        RenderScene(batch, settings, ui, updateStatus());
        Framebuffer::BindDefault();

        Image image = target.readPixels();
        image.flipVertically();
        ImageIO::Save(image, framePath);
        window.reset();
        Terminate();
        return 0;
    }

    while (!WindowShouldClose()) {
        if (IsKeyDown(Key::Escape)) window->setCloseRequested(true);
        if (IsKeyPressed(Key::T)) pointShadows = !pointShadows;
        if (IsKeyPressed(Key::M)) msaa = NextSampleCount(msaa);
        if (IsKeyPressed(Key::P)) {
            path = path == RenderPath::Deferred ? RenderPath::Forward : RenderPath::Deferred;
        }
        if (IsKeyPressed(Key::Num1)) shading = 0;
        if (IsKeyPressed(Key::Num2)) shading = 1;
        if (IsKeyPressed(Key::Num3)) shading = 2;

        Render3dSettings settings =
            MakeSettings(lights, msaa, path, pointShadows, shadowResolution);
        settings.shading = shading == 0   ? ShadingModel::Flat
                           : shading == 1 ? ShadingModel::Phong
                                          : ShadingModel::Pbr;

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        RenderScene(batch, settings, ui, updateStatus());

        PollEvents();
        SwapBuffers();
    }

    window.reset();
    Terminate();
    return 0;
}
