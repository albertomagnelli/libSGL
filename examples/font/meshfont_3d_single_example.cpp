// ─────────────────────────────────────────────────────────────────────────────
// meshfont_3d_single_example – ein einzelnes extrudiertes 'b' um die Y-Achse
//
// Minimalbeispiel zum Inspizieren der Glyphen-Seitenflächen:
//   * Font3d-Glyphe 'b' als interleaved Puffer (Position, Normale, Farbe)
//   * dieselbe Blinn-Phong-Beleuchtung wie meshfont_3d_example
//   * langsame Rotation um die Y-Achse
//   * F schaltet Drahtgitter an/aus
//   * S schaltet zwischen eigenem Meshfont-Shader und Render3d/Batch3d um
//
//   ./sgl_example_meshfont3d_single
//   ./sgl_example_meshfont3d_single --frame bild.png [breite höhe] [--time 1.7]
//   ./sgl_example_meshfont3d_single --frame bild.png --render3d
// ─────────────────────────────────────────────────────────────────────────────

#include "FontExampleCommon.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

using namespace sgl;
using namespace gl;

namespace {

constexpr f32 kGlyphSize = 1.5f;
constexpr f32 kGlyphDepthEm = 0.22f;
constexpr f32 kRotationSpeed = 0.35f; // Radiant pro Sekunde

struct Vertex3d {
    vec3 position;
    vec3 normal;
    vec3 color;
};

struct GlyphMeshData {
    std::vector<Vertex3d> vertices;
    std::vector<u32> indices;
};

// Baut genau eine Glyphe und zentriert sie um den Ursprung.
GlyphMeshData BuildGlyph(const Font3d& font, const u32 codepoint, vec3& centerOut) {
    GlyphMeshData mesh;
    const GlyphMesh3d glyph = font.glyphMesh3d(codepoint, kGlyphDepthEm, MeshQuality::Normal);
    if (glyph.isEmpty()) return mesh;

    vec3 minimum = glyph.positions.front();
    vec3 maximum = minimum;
    for (const vec3& point : glyph.positions) {
        minimum = glm::min(minimum, point);
        maximum = glm::max(maximum, point);
    }
    const vec3 center = (minimum + maximum) * 0.5f;
    centerOut = center;

    mesh.vertices.reserve(glyph.positions.size());
    for (std::size_t i = 0; i < glyph.positions.size(); ++i) {
        const vec3& point = glyph.positions[i];
        const vec3 normal = i < glyph.normals.size() ? glyph.normals[i] : vec3(0.0f, 0.0f, 1.0f);
        Vertex3d vertex;
        vertex.position = (point - center) * kGlyphSize;
        vertex.normal = normal;
        vertex.color = vec3(0.80f, 0.84f, 0.92f);
        mesh.vertices.push_back(vertex);
    }
    mesh.indices = glyph.indices;
    return mesh;
}

GlyphMeshData BuildFloor(const f32 halfSize, const f32 y) {
    GlyphMeshData floor;
    const f32 extent[] = {-halfSize, halfSize};
    for (i32 z = 0; z < 2; ++z) {
        for (i32 x = 0; x < 2; ++x) {
            Vertex3d vertex;
            vertex.position = vec3(extent[x], y, extent[z]);
            vertex.normal = vec3(0.0f, 1.0f, 0.0f);
            vertex.color = vec3(0.10f, 0.11f, 0.14f);
            floor.vertices.push_back(vertex);
        }
    }
    floor.indices = {0, 2, 1, 1, 2, 3};
    return floor;
}

const char* const kTextShader = R"(
#pragma stage vertex
#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;

uniform mat4 uMvp;
uniform mat4 uModel;
uniform mat3 uNormalMatrix;

out vec3 vWorld;
out vec3 vNormal;
out vec3 vColor;

void main() {
    vec4 world = uModel * vec4(aPosition, 1.0);
    vWorld = world.xyz;
    vNormal = normalize(uNormalMatrix * aNormal);
    vColor = aColor;
    gl_Position = uMvp * vec4(aPosition, 1.0);
}
#pragma stage fragment
#version 330 core
in vec3 vWorld;
in vec3 vNormal;
in vec3 vColor;
out vec4 fragColor;

uniform vec3  uCamera;
uniform vec3  uKeyLight;
uniform vec3  uFillLight;
uniform float uAmbient;
uniform vec3  uRimColor;

void main() {
    vec3 normal = normalize(vNormal);
    vec3 viewDir = normalize(uCamera - vWorld);

    vec3 keyDir = normalize(uKeyLight);
    float keyDiffuse = max(dot(normal, keyDir), 0.0);
    vec3 halfDir = normalize(keyDir + viewDir);
    float keySpecular = pow(max(dot(normal, halfDir), 0.0), 48.0) * 0.45;

    float fillDiffuse = max(dot(normal, normalize(uFillLight)), 0.0) * 0.35;
    float rim = pow(1.0 - max(dot(normal, viewDir), 0.0), 3.0) * 0.5;

    vec3 colour = vColor * (uAmbient + keyDiffuse * 1.05 + fillDiffuse);
    colour += vec3(keySpecular);
    colour += uRimColor * rim;
    fragColor = vec4(colour, 1.0);
}
)";

const char* const kFloorShader = R"(
#pragma stage vertex
#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;

uniform mat4 uMvp;
out vec3 vWorld;

void main() {
    vWorld = aPosition;
    gl_Position = uMvp * vec4(aPosition, 1.0);
}
#pragma stage fragment
#version 330 core
in vec3 vWorld;
out vec4 fragColor;

uniform vec3  uBaseColor;
uniform float uTime;
uniform vec3  uCenter;
uniform vec2  uExtent;

void main() {
    vec2 grid = abs(fract(vWorld.xz / 35.0) - 0.5);
    float lines = smoothstep(0.47, 0.5, max(grid.x, grid.y)) * 0.20;

    vec2 offset = (vWorld.xz - uCenter.xz) / uExtent;
    float shadow = smoothstep(1.0, 0.15, length(offset)) * 0.75;
    float fade = smoothstep(14.0, 3.0, length(vWorld.xz - uCenter.xz));

    vec3 colour = uBaseColor * (0.55 + lines);
    colour = mix(colour, colour * 0.25, shadow);
    fragColor = vec4(colour, fade);
}
)";

struct GpuMesh {
    GLuint vao{0};
    GLuint vbo{0};
    GLuint ebo{0};
    GLsizei indexCount{0};
};

GpuMesh Upload(const GlyphMeshData& mesh) {
    GpuMesh gpu;
    glCreateVertexArrays(1, &gpu.vao);
    glCreateBuffers(1, &gpu.vbo);
    glCreateBuffers(1, &gpu.ebo);

    glNamedBufferData(gpu.vbo, static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(Vertex3d)),
                      mesh.vertices.data(), GL_STATIC_DRAW);
    glNamedBufferData(gpu.ebo, static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(u32)),
                      mesh.indices.data(), GL_STATIC_DRAW);

    constexpr GLsizei stride = sizeof(Vertex3d);
    constexpr GLsizei offsetNormal = sizeof(vec3);
    constexpr GLsizei offsetColor = 2 * sizeof(vec3);

    glVertexArrayVertexBuffer(gpu.vao, 0, gpu.vbo, 0, stride);
    glVertexArrayAttribFormat(gpu.vao, 0, 3, GL_FLOAT, GL_FALSE, 0);
    glVertexArrayAttribBinding(gpu.vao, 0, 0);
    glEnableVertexArrayAttrib(gpu.vao, 0);
    glVertexArrayAttribFormat(gpu.vao, 1, 3, GL_FLOAT, GL_FALSE, offsetNormal);
    glVertexArrayAttribBinding(gpu.vao, 1, 0);
    glEnableVertexArrayAttrib(gpu.vao, 1);
    glVertexArrayAttribFormat(gpu.vao, 2, 3, GL_FLOAT, GL_FALSE, offsetColor);
    glVertexArrayAttribBinding(gpu.vao, 2, 0);
    glEnableVertexArrayAttrib(gpu.vao, 2);
    glVertexArrayElementBuffer(gpu.vao, gpu.ebo);

    gpu.indexCount = static_cast<GLsizei>(mesh.indices.size());
    return gpu;
}

struct TextScene {
    GpuMesh glyph;
    GpuMesh floor;
    Shader textShader;
    Shader floorShader;
};

void DrawScene(TextScene& scene, const i32 width, const i32 height, const f32 time,
               const bool wireframe) {
    glViewport(0, 0, width, height);
    glEnable(GL_DEPTH_TEST);
    glClearColor(0.04f, 0.05f, 0.08f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const f32 angle = time * kRotationSpeed;
    const vec3 eye(0.0f, 0.30f, 2.4f);
    const mat4 view = glm::lookAt(eye, vec3(0.0f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f));
    const mat4 projection =
        glm::perspective(glm::radians(38.0f), static_cast<f32>(width) / static_cast<f32>(height),
                         0.1f, 100.0f);
    const mat4 model = glm::rotate(mat4(1.0f), angle, vec3(0.0f, 1.0f, 0.0f));

    // ── Boden ────────────────────────────────────────────────────────────────
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glBindVertexArray(scene.floor.vao);
    scene.floorShader.use();
    scene.floorShader.setUniform("uMvp", projection * view);
    scene.floorShader.setUniform("uBaseColor", vec3(0.10f, 0.11f, 0.14f));
    scene.floorShader.setUniform("uTime", time);
    scene.floorShader.setUniform("uCenter", vec3(0.0f));
    scene.floorShader.setUniform("uExtent", vec2(1.4f, 0.9f));
    glDrawElements(GL_TRIANGLES, scene.floor.indexCount, GL_UNSIGNED_INT, nullptr);

    // ── Glyphe ───────────────────────────────────────────────────────────────
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL);

    glBindVertexArray(scene.glyph.vao);
    scene.textShader.use();
    scene.textShader.setUniform("uMvp", projection * view * model);
    scene.textShader.setUniform("uModel", model);
    scene.textShader.setUniform("uNormalMatrix", glm::transpose(glm::inverse(mat3(model))));
    scene.textShader.setUniform("uCamera", eye);
    scene.textShader.setUniform("uKeyLight", vec3(-0.45f, 0.85f, 0.55f));
    scene.textShader.setUniform("uFillLight", vec3(0.65f, 0.25f, -0.70f));
    scene.textShader.setUniform("uAmbient", 0.22f);
    scene.textShader.setUniform("uRimColor", vec3(0.30f, 0.45f, 0.85f));
    glDrawElements(GL_TRIANGLES, scene.glyph.indexCount, GL_UNSIGNED_INT, nullptr);

    Shader::Unbind();
    glBindVertexArray(0);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}

// Gleiche Szene über den allgemeinen Render3d/Batch3d-Pfad. Damit lässt sich
// direkt vergleichen, ob ein Glyphen-/Shader-Problem oder der Render3d-Pfad
// (Material, Beleuchtung, Texturen, MSAA, …) die Ursache ist.
void DrawSceneBatch3d(const Font3d& font, const vec3& glyphCenterEm, const i32 width,
                      const i32 height, const f32 time, const bool wireframe) {
    glViewport(0, 0, width, height);

    const f32 angle = time * kRotationSpeed;
    const mat4 model =
        glm::rotate(mat4(1.0f), angle, vec3(0.0f, 1.0f, 0.0f)) *
        glm::translate(mat4(1.0f), -glyphCenterEm * kGlyphSize);

    Batch3d batch;
    BeginBatch3d(&batch);
    DrawBox(vec3(0.0f, -0.62f, 0.0f), vec3(12.0f, 0.1f, 12.0f),
            Color{26, 28, 36, 255});
    DrawText(font, "b", model, kGlyphSize, kGlyphDepthEm, WHITE);
    EndBatch3d();

    Render3dSettings settings;
    settings.camera.position = vec3(0.0f, 0.30f, 2.4f);
    settings.camera.target = vec3(0.0f);
    settings.camera.fovYDegrees = 38.0f;
    settings.camera.nearPlane = 0.1f;
    settings.camera.farPlane = 100.0f;

    settings.shading = ShadingModel::Pbr;
    settings.path = RenderPath::Forward;
    settings.shadows.mode = ShadowMode::None;

    // Key-Licht wie im direkten Shader: uKeyLight ist die Richtung *zur*
    // Lichtquelle, Render3d erwartet die Ausbreitungsrichtung.
    settings.shadowLight.direction = vec3(0.45f, -0.85f, -0.55f);
    settings.shadowLight.color = vec3(0.95f, 0.98f, 1.0f);
    settings.shadowLight.intensity = 2.5f;

    settings.lightCount = 1;
    settings.lights[0].type = LightType::Directional;
    settings.lights[0].direction = vec3(-0.65f, -0.25f, 0.70f);
    settings.lights[0].color = vec3(0.55f, 0.65f, 0.95f);
    settings.lights[0].intensity = 0.5f;

    settings.msaaSamples = SampleCount::Four;
    settings.exposure = 1.0f;
    settings.clearColor = Color{10, 12, 18, 255};
    settings.gpuCulling = false;
    settings.bindlessTextures = true;

    glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL);
    BeginRender3d(&batch, settings);
    EndRender3d();
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
}

bool RenderFrameToFile(const std::string& file, const i32 width, const i32 height,
                       const f32 time, const bool useBatch3d) {
    auto window = fontdemo::CreateWindow(width, height, "sgl (headless)", 0, false);
    if (!window) {
        SLOGE("Kein OpenGL-Kontext fuer den Headless-Modus verfuegbar.");
        return false;
    }

    const std::filesystem::path fontFile = FindSystemFont();
    if (fontFile.empty()) {
        SLOGE("Keine Schrift gefunden (SGL_FONT setzen).");
        return false;
    }
    const Font3d font = Font3d::FromFile(fontFile);

    vec3 glyphCenterEm{0.0f};
    const GlyphMeshData glyphMesh = BuildGlyph(font, U'b', glyphCenterEm);

    if (useBatch3d) {
        DrawSceneBatch3d(font, glyphCenterEm, width, height, time, false);
    } else {
        TextScene scene;
        scene.textShader = Shader::FromSource(kTextShader);
        scene.floorShader = Shader::FromSource(kFloorShader);
        scene.glyph = Upload(glyphMesh);
        scene.floor = Upload(BuildFloor(12.0f, -0.62f));
        DrawScene(scene, width, height, time, false);
    }

    std::vector<u8> pixels(static_cast<std::size_t>(width) * height * 4);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    Image image(width, height, ImageFormat::Rgba);
    std::memcpy(image.getData(), pixels.data(), pixels.size());
    image.flipVertically();
    ImageIO::Save(image, file);
    return true;
}

}  // namespace

int main(int argc, char** argv) {
    if (!fontdemo::Initialize()) {
        return 1;
    }

    if (argc >= 3 && std::string(argv[1]) == "--frame") {
        std::string framePath;
        i32 width = 1280;
        i32 height = 720;
        f32 time = 1.7f;
        bool useBatch3d = false;
        i32 positional = 0;

        for (i32 i = 1; i < argc; ++i) {
            if (std::strcmp(argv[i], "--frame") == 0 && i + 1 < argc) {
                framePath = argv[++i];
            } else if (std::strcmp(argv[i], "--time") == 0 && i + 1 < argc) {
                time = static_cast<f32>(std::atof(argv[++i]));
            } else if (std::strcmp(argv[i], "--render3d") == 0) {
                useBatch3d = true;
            } else if (!framePath.empty() && positional == 0) {
                width = static_cast<i32>(std::strtol(argv[i], nullptr, 10));
                ++positional;
            } else if (!framePath.empty() && positional == 1) {
                height = static_cast<i32>(std::strtol(argv[i], nullptr, 10));
                ++positional;
            }
        }

        const bool ok = RenderFrameToFile(framePath, width, height, time, useBatch3d);
        sgl::Terminate();
        return ok ? 0 : 1;
    }

    auto window = fontdemo::CreateWindow(1280, 720, "sgl · Font3d · einzelnes 'b'", 4, true);
    if (!window) {
        SLOGE("Fenster nicht moeglich. Headless: %s --frame bild.png", argv[0]);
        sgl::Terminate();
        return 1;
    }

    const std::filesystem::path fontFile = FindSystemFont();
    if (fontFile.empty()) {
        SLOGE("Keine Schrift gefunden (SGL_FONT setzen).");
        window.reset();
        sgl::Terminate();
        return 1;
    }
    const Font3d font = Font3d::FromFile(fontFile);

    vec3 glyphCenterEm{0.0f};
    const GlyphMeshData glyphMesh = BuildGlyph(font, U'b', glyphCenterEm);

    TextScene scene;
    scene.textShader = Shader::FromSource(kTextShader);
    scene.floorShader = Shader::FromSource(kFloorShader);
    scene.glyph = Upload(glyphMesh);
    scene.floor = Upload(BuildFloor(12.0f, -0.62f));

    bool wireframe = false;
    bool useBatch3d = false;
    window->setKeyCallback([&](const Key key, i32, const KeyAction action, Modifiers) {
        if (action != KeyAction::Press) {
            return;
        }
        if (key == Key::Escape) {
            window->setCloseRequested(true);
        } else if (key == Key::F) {
            wireframe = !wireframe;
        } else if (key == Key::S) {
            useBatch3d = !useBatch3d;
            window->setTitle(useBatch3d ? "sgl · Font3d · 'b' · Render3d/Batch3d"
                                        : "sgl · Font3d · 'b' · Meshfont-Shader");
        }
    });

    while (!window->isCloseRequested()) {
        window->makeContextCurrent();
        const ivec2 framebuffer = window->getFramebufferSize();
        if (framebuffer.x > 0 && framebuffer.y > 0) {
            const f32 time = static_cast<f32>(sgl::GetTime());
            if (useBatch3d) {
                DrawSceneBatch3d(font, glyphCenterEm, framebuffer.x, framebuffer.y, time,
                                 wireframe);
            } else {
                DrawScene(scene, framebuffer.x, framebuffer.y, time, wireframe);
            }
            window->swapBuffers();
        }
        sgl::PollEvents();
    }

    window.reset();
    sgl::Terminate();
    return 0;
}

