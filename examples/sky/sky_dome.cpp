// ─────────────────────────────────────────────────────────────────────────────
// sky_dome – prozeduraler Himmel mit Render3d
//
// Zeigt SkyDome (Atmosphaere, Sonne/Mond, Sterne, volumetrische Wolken) hinter
// einer kleinen 3D-Szene. Der Himmel wird von Render3d in das HDR-Ziel
// gezeichnet und mit der Szene zusammen tonemappt.
//
//   ./sgl_example_sky_dome
//   ./sgl_example_sky_dome --frame /tmp/sky_dome.png
//   ./sgl_example_sky_dome --cloud-steps 16 --render-scale 0.5
//
//   + / - : Tageszeit
//   C     : Wolken an/aus
//   S     : Schatten an/aus
//   P     : Forward/Deferred
//   X     : MSAA 1x/2x/4x/8x
//   Esc   : beenden
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/sgl.hpp>

#include "ExampleCommon.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

using namespace sgl;
using namespace gl;

namespace {

f32 SmoothStep(const f32 edge0, const f32 edge1, const f32 value) {
    const f32 t = std::clamp((value - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

void BuildScene(Batch3d& batch) {
    BeginBatch3d(&batch);

    DrawBox(vec3(0.0f, -0.05f, 0.0f), vec3(120.0f, 0.1f, 120.0f), Color{70, 74, 82, 255});

    DrawSphere(glm::translate(mat4(1.0f), vec3(0.0f, 1.25f, 0.0f)) *
                   glm::scale(mat4(1.0f), vec3(1.2f)),
               Color{215, 210, 200, 255}, 48, 24);

    DrawCube(glm::translate(mat4(1.0f), vec3(-2.6f, 0.75f, 0.4f)) *
                 glm::scale(mat4(1.0f), vec3(1.5f)),
             Color{180, 95, 70, 255});

    DrawTorus(glm::translate(mat4(1.0f), vec3(2.7f, 0.8f, -0.3f)) *
                  glm::rotate(mat4(1.0f), glm::radians(90.0f), vec3(1.0f, 0.0f, 0.0f)) *
                  glm::scale(mat4(1.0f), vec3(2.2f)),
              Color{90, 150, 210, 255}, 48, 20);

    EndBatch3d();
}

Render3dSettings MakeSettings(const SkyDome& sky, const RenderPath path, const SampleCount msaa,
                              const bool shadows) {
    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 2.4f, 10.0f);
    settings.camera.target = vec3(0.0f, 2.6f, 0.0f);
    settings.camera.fovYDegrees = 45.0f;
    settings.shading = ShadingModel::Pbr;
    settings.path = path;
    settings.shadows.mode = shadows ? ShadowMode::Simple : ShadowMode::None;
    settings.shadows.pcfKernel = 3;
    settings.shadowLight.color = vec3(1.0f, 0.94f, 0.84f);

    const vec3 sun = sky.sunDirection();
    const vec3 moon = sky.moonDirection();

    // 0 = Sonne unter dem Horizont, 1 = voller Tag. Damit blenden die
    // Schatten beim Sonnenuntergang weich aus und beim Sonnenaufgang ein.
    const f32 daylight = SmoothStep(-0.12f, 0.12f, sun.y);

    settings.shadowLight.direction = -sun;
    settings.shadowLight.intensity = 2.4f * daylight;
    settings.shadows.strength = daylight;

    // Nachts übernimmt der Mond als eigenes, schattenloses Licht; ein
    // schwaches Fill haelt die Objekte auch in der Daemmerung sichtbar.
    settings.lightCount = 2;
    settings.lights[0].type = LightType::Directional;
    settings.lights[0].direction = -moon;
    settings.lights[0].color = vec3(0.70f, 0.80f, 1.0f);
    settings.lights[0].intensity = 0.7f * (1.0f - daylight);

    settings.lights[1].type = LightType::Directional;
    settings.lights[1].direction = vec3(0.2f, -1.0f, 0.35f);
    settings.lights[1].color = vec3(0.55f, 0.65f, 0.95f);
    settings.lights[1].intensity = 0.5f;

    settings.skyDome = &sky;
    settings.exposure = 1.1f;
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
    f32 startTime = 16.8f;
    i32 cloudSteps = 24;
    f32 renderScale = 0.5f;
    for (i32 i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frame") == 0 && i + 1 < argc) {
            framePath = argv[++i];
        } else if (std::strcmp(argv[i], "--msaa") == 0 && i + 1 < argc) {
            msaa = example::SampleCountFromInt(std::atoi(argv[++i]));
        } else if (std::strcmp(argv[i], "--deferred") == 0) {
            deferred = true;
        } else if (std::strcmp(argv[i], "--time") == 0 && i + 1 < argc) {
            startTime = static_cast<f32>(std::atof(argv[++i]));
        } else if (std::strcmp(argv[i], "--cloud-steps") == 0 && i + 1 < argc) {
            cloudSteps = std::clamp(std::atoi(argv[++i]), 4, 128);
        } else if (std::strcmp(argv[i], "--render-scale") == 0 && i + 1 < argc) {
            renderScale = std::clamp(static_cast<f32>(std::atof(argv[++i])), 0.25f, 1.0f);
        }
    }

    std::unique_ptr<Window> window;
    if (!framePath.empty()) {
        WindowHints hints;
        hints.width = 1280;
        hints.height = 720;
        hints.title = "sgl SkyDome";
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
        window = CreateWindow(1280, 720, "sgl SkyDome").value();
    }

    glClearColor(0.06f, 0.07f, 0.09f, 1.0f);

    SkyDome sky;
    SkyDome::Config config;
    config.timeOfDay = std::clamp(startTime, 0.0f, 24.0f);
    config.noiseSize = 64;
    config.cloudSteps = cloudSteps;
    config.cloudScale = 2200.0f;
    config.cloudCoverage = 0.5f;
    config.hdrOutput = true;
    // Volumetrische Wolken sind teuer; halbe Aufloesung mit bilinearem
    // Hochskalieren ist deutlich schneller und bei Wolken kaum sichtbar.
    config.renderScale = renderScale;
    if (!sky.create(config)) {
        std::fprintf(stderr, "SkyDome konnte nicht erzeugt werden.\n");
        return 1;
    }

    Batch3d batch;
    BuildScene(batch);

    Batch2d ui;
    RenderPath path = deferred ? RenderPath::Deferred : RenderPath::Forward;
    bool clouds = true;
    bool shadows = true;
    f32 timeOfDay = config.timeOfDay;

    const auto status = [&]() {
        static char text[192] = {};
        std::snprintf(text, sizeof(text),
                      "SkyDome  |  %.2f h  |  %s  |  Wolken %s  |  Schatten %s  |  MSAA %s",
                      sky.timeOfDay(), path == RenderPath::Deferred ? "Deferred" : "Forward",
                      clouds ? "an" : "aus", shadows ? "an" : "aus", ToString(msaa));
        return text;
    };

    if (!framePath.empty()) {
        sky.update(1.0f);
        const Render3dSettings settings = MakeSettings(sky, path, msaa, shadows);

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
        sky.unload();
        window.reset();
        Terminate();
        return 0;
    }

    f64 lastTime = GetTime();

    while (!WindowShouldClose()) {
        if (IsKeyDown(Key::Escape))
            window->setCloseRequested(true);
        if (IsKeyPressed(Key::P)) {
            path = path == RenderPath::Deferred ? RenderPath::Forward : RenderPath::Deferred;
        }
        if (IsKeyPressed(Key::X))
            msaa = example::NextSampleCount(msaa);
        if (IsKeyPressed(Key::C)) {
            clouds = !clouds;
            sky.setCloudsVisible(clouds);
        }
        if (IsKeyPressed(Key::S))
            shadows = !shadows;
        if (IsKeyDown(Key::Equal) || IsKeyDown(Key::KPAdd)) {
            timeOfDay = std::min(timeOfDay + 0.05f, 24.0f);
            sky.setTimeOfDay(timeOfDay);
        }
        if (IsKeyDown(Key::Minus) || IsKeyDown(Key::KPSubtract)) {
            timeOfDay = std::max(timeOfDay - 0.05f, 0.0f);
            sky.setTimeOfDay(timeOfDay);
        }

        const f64 now = GetTime();
        sky.update(static_cast<f32>(now - lastTime));
        lastTime = now;

        const Render3dSettings settings = MakeSettings(sky, path, msaa, shadows);

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        RenderScene(batch, settings, ui, status());

        PollEvents();
        SwapBuffers();
    }

    sky.unload();
    window.reset();
    Terminate();
    return 0;
}
