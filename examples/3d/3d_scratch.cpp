// ─────────────────────────────────────────────────────────────────────────────
// 3d_scratch – prozedurale 3D-Szene für Render3d
//
// Zeigt alle prozeduralen Primitive, 16 zusätzliche Lichter, Forward/Deferred,
// Flat/Phong/PBR, einfache und kaskadierte Schatten, CPU-/GPU-Culling und den
// Bindless-Texturpfad.
//
//   Maus links ziehen : Kamera orbiten
//   Mausrad           : Zoom
//   1 / 2 / 3         : Flat / Phong / PBR
//   F / D             : Forward / Deferred
//   S                 : Schatten aus / simple / cascaded
//   C                 : GPU-Culling an/aus
//   B                 : Bindless an/aus
//   M                 : MSAA 1x/2x/4x/8x
//   + / -             : Exposure
//   Esc               : beenden
//
// Headless: ./sgl_example_3d_scratch --frame /tmp/scratch.png [--msaa 4] [--deferred]
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/sgl.hpp>

#include "ExampleCommon.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <cstdio>
#include <cstring>
#include <fstream>

#include <glm/gtc/matrix_transform.hpp>

using namespace sgl;
using namespace gl;

namespace {

enum class ShadowCycle : i32 { None = 0, Simple = 1, Cascaded = 2 };

Color LightColor(const i32 index) {
    return FromHsv(Hsv{.h = static_cast<f32>(index) * (360.0f / 16.0f), .s = 0.75f, .v = 1.0f});
}

int RunBenchmark(const u32 count, const std::filesystem::path& csvPath) {
    const u32 side = static_cast<u32>(std::ceil(std::sqrt(static_cast<f32>(count))));

    Batch3d batch;
    BeginBatch3d(&batch);
    for (u32 i = 0; i < count; ++i) {
        constexpr f32 spacing = 2.0f;
        const f32 x       = static_cast<f32>(i % side) * spacing - static_cast<f32>(side) * spacing * 0.5f;
        const f32 z       = static_cast<f32>(i / side) * spacing - static_cast<f32>(side) * spacing * 0.5f;
        DrawCube(glm::translate(mat4(1.0f), vec3(x, 0.0f, z)), Color{200, 120, 60, 255});
    }
    EndBatch3d();

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 35.0f, 70.0f);
    settings.camera.target = vec3(0.0f, 0.0f, 0.0f);
    settings.camera.fovYDegrees = 55.0f;
    settings.path = RenderPath::Forward;
    settings.shadows.mode = ShadowMode::None;
    settings.frustumCulling = true;
    settings.gpuCullingThreshold = 0; // Benchmarks erzwingen den gewaehlten Pfad.
    settings.bindlessTextures = false;

    std::ofstream csv;
    if (!csvPath.empty()) {
        csv.open(csvPath, std::ios::trunc);
        if (!csv) {
            std::fprintf(stderr, "CSV: %s\n", csvPath.string().c_str());
            return 1;
        }
    }
    const auto write = [&](const char* mode, const Render3dStats& stats, const u32 frames) {
        if (csv) {
            csv << mode << ',' << frames << ',' << stats.instances << ',' << stats.visible << ','
                << stats.culled << ',' << stats.drawCalls << ','
                << (stats.gpuTimeMs) << ',' << stats.stateChanges << '\n';
        }
        std::printf("%-8s instances=%llu visible=%llu culled=%llu drawCalls=%llu gpuMs=%.3f\n",
                    mode, static_cast<unsigned long long>(stats.instances),
                    static_cast<unsigned long long>(stats.visible),
                    static_cast<unsigned long long>(stats.culled),
                    static_cast<unsigned long long>(stats.drawCalls), stats.gpuTimeMs);
    };

    if (csv) {
        csv << "mode,frames,instances,visible,culled,drawCalls,gpuTimeMs,stateChanges\n";
    }

    for (const bool gpu : {false, true}) {
        constexpr u32 kFrames = 30;
        settings.gpuCulling   = gpu;
        for (u32 warmup = 0; warmup < 3; ++warmup) {
            BeginRender3d(&batch, settings);
            EndRender3d();
        }

        Render3dStats accumulated;
        for (u32 frame = 0; frame < kFrames; ++frame) {
            BeginRender3d(&batch, settings);
            EndRender3d();
            const Render3dStats stats = GetLastRender3dStats();
            accumulated.instances = stats.instances;
            accumulated.visible += stats.visible;
            accumulated.culled += stats.culled;
            accumulated.drawCalls += stats.drawCalls;
            accumulated.gpuTimeMs += stats.gpuTimeMs;
            accumulated.stateChanges += stats.stateChanges;
        }
        accumulated.visible /= kFrames;
        accumulated.culled /= kFrames;
        accumulated.drawCalls /= kFrames;
        accumulated.gpuTimeMs /= static_cast<f32>(kFrames);
        accumulated.stateChanges /= kFrames;
        write(gpu ? "gpu" : "cpu", accumulated, kFrames);
    }

    return 0;
}

}  // namespace

auto main(int argc, char** argv) -> i32 {
    std::filesystem::path framePath;
    std::filesystem::path csvPath;
    auto msaa = SampleCount::One;
    bool deferred = false;
    u32 benchmarkCount = 0;
    for (i32 i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frame") == 0 && i + 1 < argc) {
            framePath = argv[++i];
        } else if (std::strcmp(argv[i], "--msaa") == 0 && i + 1 < argc) {
            msaa = example::SampleCountFromInt(std::atoi(argv[++i]));
        } else if (std::strcmp(argv[i], "--deferred") == 0) {
            deferred = true;
        } else if (std::strcmp(argv[i], "--benchmark") == 0 && i + 1 < argc) {
            benchmarkCount = static_cast<u32>(std::max(std::atoi(argv[++i]), 0));
        } else if (std::strcmp(argv[i], "--csv") == 0 && i + 1 < argc) {
            csvPath = argv[++i];
        }
    }

    std::unique_ptr<Window> window;
    if (!framePath.empty() || benchmarkCount > 0) {
        WindowHints hints;
        hints.width = 1280;
        hints.height = 720;
        hints.title = "3D Scratch";
        hints.visible = false;
        hints.contextVersionMajor = 4;
        hints.contextVersionMinor = 6;
        hints.contextProfile = ContextProfile::Core;
        hints.clientApi=ClientApi::OpenGL;
        hints.contextApi=ContextApi::Native;
        auto created = InitWindow(hints);
        if (!created) {
            std::fprintf(stderr, "Fenster: %s\n", created.error().message.c_str());
            return 1;
        }
        window = std::move(*created);
    } else {
        window = CreateWindow(1280, 720, "3D Scratch").value();
    }
    glClearColor(0.04f, 0.05f, 0.08f, 1.0f);

    if (benchmarkCount > 0) {
        return RunBenchmark(benchmarkCount, csvPath);
    }

    Font3d textFont;
    if (const std::filesystem::path path = FindSystemFont(); !path.empty()) {
        try {
            textFont = Font3d::FromFile(path);
        } catch (const std::exception&) {
            // Ohne Systemschrift bleibt der 3D-Text aus.
        }
    }

    Batch3d batch;
    BeginBatch3d(&batch);

    // Boden
    DrawBox(vec3(0.0f, -0.62f, 0.0f), vec3(18.0f, 0.15f, 18.0f), Color{90, 96, 108, 255});

    // Hintergrundplatte und 3D-Text aus Font3d.
    DrawPlane(glm::translate(mat4(1.0f), vec3(0.0f, 0.0f, -4.0f)) *
                  glm::rotate(mat4(1.0f), glm::radians(90.0f), vec3(1.0f, 0.0f, 0.0f)) *
                  glm::scale(mat4(1.0f), vec3(10.0f, 4.0f, 1.0f)),
              Color{36, 46, 64, 255});

    if (textFont.isValid()) {
        DrawText(textFont, "libSGL · Render3d", vec3(-4.2f, 1.2f, -3.8f), 0.55f, 0.12f, WHITE);
    }

    // Alle Primitive in einem Raster.
    constexpr std::array<Color, 9> colors = {
        Color{240, 120, 70, 255},  Color{120, 200, 240, 255}, Color{160, 240, 120, 255},
        Color{240, 210, 90, 255},  Color{210, 120, 240, 255}, Color{90, 240, 190, 255},
        Color{240, 120, 150, 255}, Color{130, 150, 250, 255}, Color{240, 180, 110, 255},
    };

    DrawCube(glm::translate(mat4(1.0f), vec3(-6.0f, 0.0f, 0.0f)), colors[0]);
    DrawBox(vec3(-4.0f, 0.0f, 0.0f), vec3(1.0f, 1.6f, 0.8f), colors[1]);
    DrawTetrahedron(glm::translate(mat4(1.0f), vec3(-2.0f, 0.0f, 0.0f)) *
                        glm::scale(mat4(1.0f), vec3(1.4f)),
                    colors[2]);
    DrawSphere(glm::translate(mat4(1.0f), vec3(0.0f, 0.0f, 0.0f)),
               colors[3], 40, 20);
    DrawCone(glm::translate(mat4(1.0f), vec3(2.0f, 0.0f, 0.0f)), colors[4], 40);
    DrawCylinder(glm::translate(mat4(1.0f), vec3(4.0f, 0.0f, 0.0f)), colors[5], 40);
    DrawPyramid(glm::translate(mat4(1.0f), vec3(6.0f, 0.0f, 0.0f)), colors[6]);
    DrawTorus(glm::translate(mat4(1.0f), vec3(-3.0f, 1.6f, 0.0f)) *
                  glm::rotate(mat4(1.0f), glm::radians(90.0f), vec3(1.0f, 0.0f, 0.0f)),
              colors[7], 48, 20);
    DrawKnot(glm::translate(mat4(1.0f), vec3(3.0f, 2.0f, 0.0f)), colors[8], 160, 20);

    // Lichter sichtbar als kleine Kugeln.
    for (i32 i = 0; i < 16; ++i) {
        const f32 angle = static_cast<f32>(i) * (2.0f * 3.14159265f / 16.0f);
        const vec3 position(std::cos(angle) * 7.0f, 3.4f, std::sin(angle) * 7.0f);
        DrawSphere(glm::translate(mat4(1.0f), position) * glm::scale(mat4(1.0f), vec3(0.18f)),
                   LightColor(i), 12, 8);
    }

    EndBatch3d();

    Render3dSettings settings;
    settings.camera.target = vec3(0.0f, 0.8f, 0.0f);
    settings.camera.fovYDegrees = 50.0f;
    settings.shading = ShadingModel::Pbr;
    settings.path = deferred ? RenderPath::Deferred : RenderPath::Forward;
    settings.msaaSamples = msaa;
    settings.shadows.mode = ShadowMode::Simple;
    settings.shadowLight.direction = vec3(-0.7f, -1.0f, -0.5f);
    settings.shadowLight.color = vec3(0.95f, 0.98f, 1.0f);
    settings.shadowLight.intensity = 3.0f;
    settings.gpuCulling = true;
    settings.bindlessTextures = true;
    settings.exposure = 1.2f;

    for (i32 i = 0; i < 16; ++i) {
        const f32 angle = static_cast<f32>(i) * (2.0f * 3.14159265f / 16.0f);
        Light3d& light = settings.lights[static_cast<std::size_t>(i)];
        light.type = LightType::Point;
        light.position = vec3(std::cos(angle) * 7.0f, 3.4f, std::sin(angle) * 7.0f);
        const Color lightColor =
            FromHsv(Hsv{.h = static_cast<f32>(i) * (360.0f / 16.0f), .s = 0.75f, .v = 1.0f});
        light.color = vec3(lightColor.r / 255.0f, lightColor.g / 255.0f,
                           lightColor.b / 255.0f);
        light.intensity = 0.6f;
        light.range = 7.5f;
    }
    settings.lightCount = 16;

    Batch2d ui;
    f32 yaw = 38.0f;
    f32 pitch = 30.0f;
    f32 distance = 12.0f;

    auto shadowCycle = ShadowCycle::Simple;
    i32 shadowMode = 1;

    if (!framePath.empty()) {
        const f32 yawRadians = glm::radians(yaw);
        const f32 pitchRadians = glm::radians(pitch);
        settings.camera.position =
            settings.camera.target +
            vec3(std::cos(pitchRadians) * std::sin(yawRadians), std::sin(pitchRadians),
                 std::cos(pitchRadians) * std::cos(yawRadians)) *
                distance;

        FramebufferOptions options;
        options.isDepth = true;
        Framebuffer target(1280, 720, options);
        target.bind();
        target.setViewport();
        BeginRender3d(&batch, settings);
        EndRender3d();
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

        if (IsMouseButtonDown(MouseButton::Left)) {
            const vec2 delta = GetMouseDelta();
            yaw -= delta.x * 0.25f;
            pitch = std::clamp(pitch + delta.y * 0.25f, -10.0f, 80.0f);
        }
        distance = std::clamp(distance - GetMouseWheelMove() * 0.8f, 5.0f, 32.0f);

        if (IsKeyPressed(Key::Num1)) settings.shading = ShadingModel::Flat;
        if (IsKeyPressed(Key::Num2)) settings.shading = ShadingModel::Phong;
        if (IsKeyPressed(Key::Num3)) settings.shading = ShadingModel::Pbr;
        if (IsKeyPressed(Key::F)) settings.path = RenderPath::Forward;
        if (IsKeyPressed(Key::D)) settings.path = RenderPath::Deferred;
        if (IsKeyPressed(Key::C)) settings.gpuCulling = !settings.gpuCulling;
        if (IsKeyPressed(Key::B)) settings.bindlessTextures = !settings.bindlessTextures;
        if (IsKeyPressed(Key::M)) settings.msaaSamples = example::NextSampleCount(settings.msaaSamples);
        if (IsKeyPressed(Key::S)) {
            shadowMode = (shadowMode + 1) % 3;
            shadowCycle = static_cast<ShadowCycle>(shadowMode);
            settings.shadows.mode = shadowMode == 0   ? ShadowMode::None
                                    : shadowMode == 1 ? ShadowMode::Simple
                                                      : ShadowMode::Cascaded;
        }

        const bool plus = IsKeyDown(Key::Equal) || IsKeyDown(Key::KPAdd) ||
                          IsKeyDown(Key::RightBracket);
        const bool minus = IsKeyDown(Key::Minus) || IsKeyDown(Key::KPSubtract) ||
                           IsKeyDown(Key::Slash);
        if (plus) settings.exposure = std::min(settings.exposure + 0.02f, 4.0f);
        if (minus) settings.exposure = std::max(settings.exposure - 0.02f, 0.1f);

        const f32 yawRadians = glm::radians(yaw);
        const f32 pitchRadians = glm::radians(pitch);
        const vec3 offset(std::cos(pitchRadians) * std::sin(yawRadians),
                          std::sin(pitchRadians),
                          std::cos(pitchRadians) * std::cos(yawRadians));
        settings.camera.position = settings.camera.target + offset * distance;

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        BeginRender3d(&batch, settings);
        EndRender3d();

        const Render3dStats& stats = GetLastRender3dStats();
        char status[256] = {};
        std::snprintf(status, sizeof(status),
                      "Shading %s  |  %s  |  MSAA %ux  |  Schatten %s  |  Culling %s  |  "
                      "Bindless %s\n"
                      "Instanzen %llu  sichtbar %llu  gecullt %llu  Draws %llu  Lichter %u",
                      settings.shading == ShadingModel::Flat  ? "Flat"
                      : settings.shading == ShadingModel::Phong ? "Phong"
                                                                : "PBR",
                      settings.path == RenderPath::Forward ? "Forward" : "Deferred",
                      static_cast<unsigned>(stats.samples),
                      shadowCycle == ShadowCycle::None     ? "aus"
                      : shadowCycle == ShadowCycle::Simple ? "simple"
                                                           : "cascaded",
                      settings.gpuCulling ? "GPU" : "CPU",
                      stats.bindless ? "an" : "aus", static_cast<unsigned long long>(stats.instances),
                      static_cast<unsigned long long>(stats.visible),
                      static_cast<unsigned long long>(stats.culled),
                      static_cast<unsigned long long>(stats.drawCalls), stats.lights);

        BeginBatch2d(&ui);
        DrawText(status, vec2(18.0f, 18.0f), 18.0f, WHITE);
        EndBatch2d();
        BeginRender2d(&ui);
        EndRender2d();

        PollEvents();
        SwapBuffers();
    }

    window.reset();
    Terminate();
    return 0;
}
