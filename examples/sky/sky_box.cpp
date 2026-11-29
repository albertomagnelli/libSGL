// ─────────────────────────────────────────────────────────────────────────────
// sky_box – Cube-Map-Himmel mit Render3d
//
// Lädt zwei Skybox-Sätze aus examples/sky/resources und zeichnet sie über
// Render3d hinter eine kleine Szene. Der Himmel landet im HDR-Ziel und wird
// zusammen mit der Szene tonemappt.
//
//   ./sgl_example_sky_box
//   ./sgl_example_sky_box --frame /tmp/sky_box.png
//
//   1 / 2 : Skybox-Satz "sky" / "day"
//   P     : Forward/Deferred
//   X     : MSAA 1x/2x/4x/8x
//   Esc   : beenden
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/sgl.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

using namespace sgl;
using namespace gl;

namespace {

SampleCount NextSampleCount(const SampleCount current) {
    switch (current) {
    case SampleCount::One:
        return SampleCount::Two;
    case SampleCount::Two:
        return SampleCount::Four;
    case SampleCount::Four:
        return SampleCount::Eight;
    default:
        return SampleCount::One;
    }
}

SampleCount SampleCountFromInt(const i32 value) {
    switch (value) {
    case 8:
        return SampleCount::Eight;
    case 4:
        return SampleCount::Four;
    case 2:
        return SampleCount::Two;
    default:
        return SampleCount::One;
    }
}

void BuildScene(Batch3d& batch) {
    BeginBatch3d(&batch);

    DrawBox(vec3(0.0f, -0.05f, 0.0f), vec3(18.0f, 0.1f, 18.0f), Color{78, 82, 90, 255});

    DrawSphere(glm::translate(mat4(1.0f), vec3(0.0f, 1.3f, 0.0f)) *
                   glm::scale(mat4(1.0f), vec3(1.3f)),
               Color{220, 215, 205, 255}, 48, 24);

    DrawCube(glm::translate(mat4(1.0f), vec3(-2.8f, 0.8f, 0.5f)) *
                 glm::rotate(mat4(1.0f), glm::radians(20.0f), vec3(0.0f, 1.0f, 0.0f)) *
                 glm::scale(mat4(1.0f), vec3(1.6f)),
             Color{170, 100, 75, 255});

    DrawCone(glm::translate(mat4(1.0f), vec3(2.8f, 0.9f, -0.4f)) *
                 glm::scale(mat4(1.0f), vec3(1.8f)),
             Color{90, 150, 210, 255}, 40);

    EndBatch3d();
}

Render3dSettings MakeSettings(const Skybox& skybox, const RenderPath path, const SampleCount msaa) {
    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 3.4f, 9.5f);
    settings.camera.target = vec3(0.0f, 1.2f, 0.0f);
    settings.camera.fovYDegrees = 45.0f;
    settings.shading = ShadingModel::Pbr;
    settings.path = path;
    settings.shadows.mode = ShadowMode::Simple;
    settings.shadows.pcfKernel = 3;
    settings.shadowLight.direction = vec3(-0.45f, -1.0f, -0.35f);
    settings.shadowLight.color = vec3(1.0f, 0.95f, 0.86f);
    settings.shadowLight.intensity = 2.6f;
    settings.skybox = &skybox;
    settings.exposure = 1.05f;
    settings.clearColor = Color{10, 12, 18, 255};
    settings.gpuCulling = true;
    settings.bindlessTextures = true;
    settings.msaaSamples = msaa;
    return settings;
}

void RenderScene(Batch3d& batch, const Render3dSettings& settings, Batch2d& ui,
                 const char* status) {
    BeginFrame3d(settings);
    SubmitBatch3d(batch);
    EndFrame3d();

    BeginBatch2d(&ui);
    DrawText(status, vec2(18.0f, 18.0f), 20.0f, WHITE);
    EndBatch2d();
    BeginRender2d(&ui);
    EndRender2d();
}

} // namespace

auto main(int argc, char** argv) -> i32 {
    std::filesystem::path framePath;
    SampleCount msaa = SampleCount::Four;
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
        hints.title = "sgl Skybox";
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
        window = CreateWindow(1280, 720, "sgl Skybox").value();
    }

    glClearColor(0.06f, 0.07f, 0.09f, 1.0f);

    Skybox skyboxSky;
    Skybox skyboxDay;
    if (!skyboxSky.loadFromDirectory(SGL_SKY_RESOURCES "/sky")) {
        std::fprintf(stderr, "Skybox 'sky' konnte nicht geladen werden.\n");
        return 1;
    }
    if (!skyboxDay.loadFromDirectory(SGL_SKY_RESOURCES "/day")) {
        std::fprintf(stderr, "Skybox 'day' konnte nicht geladen werden.\n");
        return 1;
    }

    Batch3d batch;
    BuildScene(batch);

    Batch2d ui;
    RenderPath path = deferred ? RenderPath::Deferred : RenderPath::Forward;
    i32 set = 0;

    const auto activeSkybox = [&]() -> const Skybox& { return set == 0 ? skyboxSky : skyboxDay; };

    const auto status = [&]() {
        static char text[192] = {};
        std::snprintf(text, sizeof(text), "Skybox %s  |  %s  |  MSAA %s", set == 0 ? "sky" : "day",
                      path == RenderPath::Deferred ? "Deferred" : "Forward", ToString(msaa));
        return text;
    };

    if (!framePath.empty()) {
        const Render3dSettings settings = MakeSettings(activeSkybox(), path, msaa);

        FramebufferOptions options;
        options.isDepth = true;
        Framebuffer target(1280, 720, options);

        target.bind();
        target.setViewport();
        RenderScene(batch, settings, ui, status());
        Framebuffer::BindDefault();

        Image image = target.readPixels();
        image.flipVertically();
        ImageIO::Save(image, framePath);
        skyboxSky.unload();
        skyboxDay.unload();
        window.reset();
        Terminate();
        return 0;
    }

    while (!WindowShouldClose()) {
        if (IsKeyDown(Key::Escape))
            window->setCloseRequested(true);
        if (IsKeyPressed(Key::Num1))
            set = 0;
        if (IsKeyPressed(Key::Num2))
            set = 1;
        if (IsKeyPressed(Key::P)) {
            path = path == RenderPath::Deferred ? RenderPath::Forward : RenderPath::Deferred;
        }
        if (IsKeyPressed(Key::X))
            msaa = NextSampleCount(msaa);

        const Render3dSettings settings = MakeSettings(activeSkybox(), path, msaa);

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        RenderScene(batch, settings, ui, status());

        PollEvents();
        SwapBuffers();
    }

    skyboxSky.unload();
    skyboxDay.unload();
    window.reset();
    Terminate();
    return 0;
}
