// ─────────────────────────────────────────────────────────────────────────────
// 3d_shadow – Minimalbeispiel für Render3d
//
// Bodenplane + Würfel + einfaches Schattenmapping. Bewusst ohne zusätzliche
// Lichter, Culling-Spielereien oder Primitive.
//
//   ./sgl_example_3d_shadow
//   ./sgl_example_3d_shadow --frame /tmp/shadow.png
//
//   S : Schatten an/aus
//   M : MSAA 1x/2x/4x/8x
//   P : Forward/Deferred
//   1/2/3 : Flat/Phong/PBR
//   Esc : beenden
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/sgl.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace sgl;
using namespace gl;

namespace {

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

void RenderScene(Batch3d& ground, Batch3d& cube, const Render3dSettings& settings,
                 Batch2d& ui, const char* status) {
    // Zwei Batches in einem Frame: gemeinsame Tiefe, Schatten und Beleuchtung.
    BeginFrame3d(settings);
    SubmitBatch3d(ground);
    SubmitBatch3d(cube);
    EndFrame3d();

    BeginBatch2d(&ui);
    DrawText(status, vec2(18.0f, 18.0f), 20.0f, WHITE);
    EndBatch2d();
    BeginRender2d(&ui);
    EndRender2d();
}

}  // namespace

auto main(int argc, char** argv) -> i32 {
    std::filesystem::path framePath;
    auto msaa = SampleCount::One;
    bool deferred = false;
    for (i32 i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frame") == 0 && i + 1 < argc) {
            framePath = argv[++i];
        } else if (std::strcmp(argv[i], "--msaa") == 0 && i + 1 < argc) {
            msaa = SampleCountFromInt(std::atoi(argv[++i]));
        } else if (std::strcmp(argv[i], "--deferred") == 0) {
            deferred = true;
        }
    }

    std::unique_ptr<Window> window;
    if (!framePath.empty()) {
        WindowHints hints;
        hints.width = 1280;
        hints.height = 720;
        hints.title = "sgl 3D Shadow";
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
        window = CreateWindow(1280, 720, "sgl 3D Shadow").value();
    }

    glClearColor(0.06f, 0.07f, 0.09f, 1.0f);

    Batch3d groundBatch;
    BeginBatch3d(&groundBatch);
    // Flacher Boden (massiv, damit der Schatten sauber auf der Oberfläche liegt).
    DrawBox(vec3(0.0f, -0.05f, 0.0f), vec3(12.0f, 0.1f, 12.0f),
            Color{120, 130, 140, 255});
    EndBatch3d();

    Batch3d cubeBatch;
    BeginBatch3d(&cubeBatch);
    // Würfel mit Unterkante auf dem Boden.
    DrawBox(vec3(0.0f, 0.76f, 0.0f), vec3(1.5f, 1.5f, 1.5f),
            Color{230, 130, 70, 255});
    EndBatch3d();

    Render3dSettings settings;
    settings.camera.position = vec3(3.5f, 3.0f, 5.5f);
    settings.camera.target = vec3(0.0f, 0.7f, 0.0f);
    settings.camera.fovYDegrees = 45.0f;
    settings.shading = ShadingModel::Phong;
    settings.path = deferred ? RenderPath::Deferred : RenderPath::Forward;
    settings.shadows.mode = ShadowMode::Simple;
    settings.shadowLight.direction = vec3(0.5f, -1.0f, 0.3f);
    settings.shadowLight.color = vec3(1.0f, 0.98f, 0.95f);
    settings.shadowLight.intensity = 2.4f;
    settings.shadows.depthBias = 0.0025f;
    settings.shadows.normalBias = 0.03f;
    settings.shadows.pcfKernel = 5;
    settings.lightCount = 0;
    settings.gpuCulling = true;
    settings.bindlessTextures = true;
    settings.msaaSamples = msaa;
    settings.exposure = 1.15f;
    settings.clearColor = Color{18, 22, 30, 255};

    Batch2d ui;
    i32 shading = 1;
    bool shadows = true;

    const auto updateStatus = [&]() {
        static char status[192] = {};
        std::snprintf(status, sizeof(status), "Shading %s  |  %s  |  Schatten %s  |  MSAA %s",
                      shading == 0 ? "Flat" : shading == 1 ? "Phong" : "PBR",
                      settings.path == RenderPath::Deferred ? "Deferred" : "Forward",
                      shadows ? "an" : "aus", ToString(settings.msaaSamples));
        return status;
    };

    if (!framePath.empty()) {
        FramebufferOptions options;
        options.isDepth = true;
        Framebuffer target(1280, 720, options);

        target.bind();
        target.setViewport();
        RenderScene(groundBatch, cubeBatch, settings, ui, updateStatus());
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
        if (IsKeyPressed(Key::S)) {
            shadows = !shadows;
            settings.shadows.mode = shadows ? ShadowMode::Simple : ShadowMode::None;
        }
        if (IsKeyPressed(Key::M)) {
            settings.msaaSamples = NextSampleCount(settings.msaaSamples);
        }
        if (IsKeyPressed(Key::P)) {
            settings.path = settings.path == RenderPath::Deferred ? RenderPath::Forward
                                                                  : RenderPath::Deferred;
        }
        if (IsKeyPressed(Key::Num1)) {
            shading = 0;
            settings.shading = ShadingModel::Flat;
        }
        if (IsKeyPressed(Key::Num2)) {
            shading = 1;
            settings.shading = ShadingModel::Phong;
        }
        if (IsKeyPressed(Key::Num3)) {
            shading = 2;
            settings.shading = ShadingModel::Pbr;
        }

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        RenderScene(groundBatch, cubeBatch, settings, ui, updateStatus());

        PollEvents();
        SwapBuffers();
    }

    window.reset();
    Terminate();
    return 0;
}
