// ─────────────────────────────────────────────────────────────────────────────
// 3d_primitives – Galerie aller prozeduralen Render3d-Primitive
//
//   ./sgl_example_3d_primitives                 // alle Primitive
//   ./sgl_example_3d_primitives cube            // nur ein Primitiv
//   ./sgl_example_3d_primitives all --frame /tmp/primitives.png
//
// Tasten: 0/A = alle, 1..9 = Auswahl, K = Knoten, S = Schatten, Esc = beenden
// ─────────────────────────────────────────────────────────────────────────────

#include <sgl/sgl.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

using namespace sgl;
using namespace gl;

namespace {

enum class Primitive : i32 {
    All = 0,
    Plane,
    Cube,
    Box,
    Tetrahedron,
    Sphere,
    Cone,
    Cylinder,
    Pyramid,
    Torus,
    Knot,
};

constexpr std::array<std::pair<std::string_view, Primitive>, 11> kPrimitives = {{
    {"all", Primitive::All},
    {"plane", Primitive::Plane},
    {"cube", Primitive::Cube},
    {"box", Primitive::Box},
    {"tetrahedron", Primitive::Tetrahedron},
    {"sphere", Primitive::Sphere},
    {"cone", Primitive::Cone},
    {"cylinder", Primitive::Cylinder},
    {"pyramid", Primitive::Pyramid},
    {"torus", Primitive::Torus},
    {"knot", Primitive::Knot},
}};

const char* NameOf(const Primitive primitive) {
    for (const auto& [name, value] : kPrimitives) {
        if (value == primitive) return name.data();
    }
    return "all";
}

SampleCount SampleCountFromInt(const i32 value) {
    switch (value) {
        case 8: return SampleCount::Eight;
        case 4: return SampleCount::Four;
        case 2: return SampleCount::Two;
        default: return SampleCount::One;
    }
}

Primitive FromName(const std::string_view name) {
    for (const auto& [candidate, value] : kPrimitives) {
        if (candidate == name) return value;
    }
    return Primitive::All;
}

Color ColorOf(const Primitive primitive) {
    switch (primitive) {
    case Primitive::Plane: return Color{120, 190, 240, 255};
    case Primitive::Cube: return Color{240, 120, 70, 255};
    case Primitive::Box: return Color{120, 210, 140, 255};
    case Primitive::Tetrahedron: return Color{240, 210, 90, 255};
    case Primitive::Sphere: return Color{90, 180, 240, 255};
    case Primitive::Cone: return Color{210, 120, 240, 255};
    case Primitive::Cylinder: return Color{90, 230, 200, 255};
    case Primitive::Pyramid: return Color{240, 130, 160, 255};
    case Primitive::Torus: return Color{140, 160, 250, 255};
    case Primitive::Knot: return Color{240, 180, 110, 255};
    default: return WHITE;
    }
}

void DrawPrimitive(const Primitive primitive, const vec3 position) {
    switch (primitive) {
    case Primitive::Plane:
        // Aufrechte Fläche, Unterkante kurz über dem Boden.
        DrawPlane(glm::translate(mat4(1.0f), position + vec3(0.0f, 0.85f, 0.0f)) *
                      glm::rotate(mat4(1.0f), glm::radians(90.0f), vec3(1.0f, 0.0f, 0.0f)) *
                      glm::scale(mat4(1.0f), vec3(1.5f, 1.5f, 1.0f)),
                  ColorOf(primitive));
        break;
    case Primitive::Cube:
        DrawCube(glm::translate(mat4(1.0f), position + vec3(0.0f, 0.5f, 0.0f)),
                 ColorOf(primitive));
        break;
    case Primitive::Box:
        DrawBox(position + vec3(0.0f, 0.8f, 0.0f), vec3(0.8f, 1.6f, 0.8f),
                ColorOf(primitive));
        break;
    case Primitive::Tetrahedron:
        DrawTetrahedron(glm::translate(mat4(1.0f), position + vec3(0.0f, 0.4f, 0.0f)) *
                            glm::scale(mat4(1.0f), vec3(1.4f)),
                        ColorOf(primitive));
        break;
    case Primitive::Sphere:
        DrawSphere(glm::translate(mat4(1.0f), position + vec3(0.0f, 0.5f, 0.0f)),
                   ColorOf(primitive), 40, 20);
        break;
    case Primitive::Cone:
        DrawCone(glm::translate(mat4(1.0f), position + vec3(0.0f, 0.5f, 0.0f)),
                 ColorOf(primitive), 40);
        break;
    case Primitive::Cylinder:
        DrawCylinder(glm::translate(mat4(1.0f), position + vec3(0.0f, 0.5f, 0.0f)),
                     ColorOf(primitive), 40);
        break;
    case Primitive::Pyramid:
        DrawPyramid(glm::translate(mat4(1.0f), position + vec3(0.0f, 0.5f, 0.0f)),
                    ColorOf(primitive));
        break;
    case Primitive::Torus:
        DrawTorus(glm::translate(mat4(1.0f), position + vec3(0.0f, 0.2f, 0.0f)) *
                      glm::scale(mat4(1.0f), vec3(1.4f)),
                  ColorOf(primitive), 48, 20);
        break;
    case Primitive::Knot:
        DrawKnot(glm::translate(mat4(1.0f), position + vec3(0.0f, 0.45f, 0.0f)),
                 ColorOf(primitive), 160, 20);
        break;
    case Primitive::All:
        break;
    }
}

void BuildScene(Batch3d& batch, const Primitive selected) {
    BeginBatch3d(&batch);

    const bool all = selected == Primitive::All;
    const f32  groundWidth = all ? 30.0f : 8.0f;

    DrawBox(vec3(0.0f, -0.05f, 0.0f), vec3(groundWidth, 0.1f, all ? 6.0f : 8.0f),
            Color{120, 130, 140, 255});

    if (all) {
        constexpr std::array<Primitive, 10> order = {
            Primitive::Plane, Primitive::Cube, Primitive::Box, Primitive::Tetrahedron,
            Primitive::Sphere, Primitive::Cone, Primitive::Cylinder, Primitive::Pyramid,
            Primitive::Torus, Primitive::Knot,
        };
        for (std::size_t i = 0; i < order.size(); ++i) {
            const f32 x = (static_cast<f32>(i) - 4.5f) * 2.4f;
            DrawPrimitive(order[i], vec3(x, 0.0f, 0.0f));
        }
    } else {
        DrawPrimitive(selected, vec3(0.0f));
    }

    EndBatch3d();
}

Render3dSettings MakeSettings(const Primitive selected, const SampleCount msaa) {
    Render3dSettings settings;
    if (selected == Primitive::All) {
        settings.camera.position = vec3(0.0f, 6.0f, 18.0f);
        settings.camera.target = vec3(0.0f, 0.7f, 0.0f);
    } else {
        settings.camera.position = vec3(2.6f, 2.6f, 4.8f);
        settings.camera.target = vec3(0.0f, 0.7f, 0.0f);
    }
    settings.camera.fovYDegrees = 45.0f;
    settings.shading = ShadingModel::Phong;
    settings.shadows.mode = ShadowMode::Simple;
    settings.shadows.pcfKernel = 5;
    settings.shadowLight.direction = vec3(0.45f, -1.0f, 0.35f);
    settings.shadowLight.intensity = 2.2f;
    settings.exposure = 1.15f;
    settings.gpuCulling = true;
    settings.bindlessTextures = true;
    settings.msaaSamples = msaa;

    // Eine schwache Füllrichtung für die Schattenseiten.
    settings.lightCount = 1;
    settings.lights[0].type = LightType::Directional;
    settings.lights[0].direction = vec3(-0.5f, -0.4f, -0.6f);
    settings.lights[0].color = vec3(0.6f, 0.7f, 1.0f);
    settings.lights[0].intensity = 0.45f;
    return settings;
}

}  // namespace

auto main(int argc, char** argv) -> i32 {
    Primitive selected = Primitive::All;
    SampleCount msaa = SampleCount::One;
    std::filesystem::path framePath;

    for (i32 i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--frame" && i + 1 < argc) {
            framePath = argv[++i];
        } else if (arg == "--msaa" && i + 1 < argc) {
            msaa = SampleCountFromInt(std::atoi(argv[++i]));
        } else if (!arg.empty() && arg.front() != '-') {
            selected = FromName(arg);
        }
    }

    std::unique_ptr<Window> window;
    if (!framePath.empty()) {
        WindowHints hints;
        hints.width = 1280;
        hints.height = 720;
        hints.title = "sgl 3D Primitives";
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
        window = CreateWindow(1280, 720, "sgl 3D Primitives").value();
    }

    glClearColor(0.06f, 0.07f, 0.09f, 1.0f);

    Batch3d batch;
    Batch2d ui;

    const auto status = [&selected]() {
        static char text[96] = {};
        std::snprintf(text, sizeof(text), "Primitiv: %s  |  S Schatten",
                      NameOf(selected));
        return text;
    };

    if (!framePath.empty()) {
        BuildScene(batch, selected);
        const Render3dSettings settings = MakeSettings(selected, msaa);

        FramebufferOptions options;
        options.isDepth = true;
        Framebuffer target(1280, 720, options);

        target.bind();
        target.setViewport();
        BeginRender3d(&batch, settings);
        EndRender3d();
        BeginBatch2d(&ui);
        DrawText(status(), vec2(18.0f, 18.0f), 20.0f, WHITE);
        EndBatch2d();
        BeginRender2d(&ui);
        EndRender2d();
        Framebuffer::BindDefault();

        Image image = target.readPixels();
        image.flipVertically();
        ImageIO::Save(image, framePath);
        window.reset();
        Terminate();
        return 0;
    }

    bool shadows = true;

    while (!WindowShouldClose()) {
        if (IsKeyDown(Key::Escape)) window->setCloseRequested(true);
        if (IsKeyPressed(Key::S)) {
            shadows = !shadows;
        }
        if (IsKeyPressed(Key::Num0) || IsKeyPressed(Key::A)) selected = Primitive::All;
        if (IsKeyPressed(Key::Num1)) selected = Primitive::Plane;
        if (IsKeyPressed(Key::Num2)) selected = Primitive::Cube;
        if (IsKeyPressed(Key::Num3)) selected = Primitive::Box;
        if (IsKeyPressed(Key::Num4)) selected = Primitive::Tetrahedron;
        if (IsKeyPressed(Key::Num5)) selected = Primitive::Sphere;
        if (IsKeyPressed(Key::Num6)) selected = Primitive::Cone;
        if (IsKeyPressed(Key::Num7)) selected = Primitive::Cylinder;
        if (IsKeyPressed(Key::Num8)) selected = Primitive::Pyramid;
        if (IsKeyPressed(Key::Num9)) selected = Primitive::Torus;
        if (IsKeyPressed(Key::K)) selected = Primitive::Knot;

        BuildScene(batch, selected);

        Render3dSettings settings = MakeSettings(selected, msaa);
        settings.shadows.mode = shadows ? ShadowMode::Simple : ShadowMode::None;

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        BeginRender3d(&batch, settings);
        EndRender3d();

        BeginBatch2d(&ui);
        DrawText(status(), vec2(18.0f, 18.0f), 20.0f, WHITE);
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
