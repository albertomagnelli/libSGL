//
// Created by ingsto on 14.11.26.
//
// Skybox: sechs Einzelbilder als Cube-Map, gezeichnet mit einem Vollbilddreieck.
//
// Der Vertex-Shader erzeugt das Dreieck aus gl_VertexID (kein Puffer noetig),
// der Fragment-Shader rechnet die Bildschirmposition ueber die inverse
// View-Projektionsmatrix in eine Weltrichtung um und liest dort die Cube-Map.
//
// Aufbau der Cube-Map: 6 Flaechen 1024x1024, Mipmaps, lineare Filterung.
// Bilder werden beim Hochladen vertikal gespiegelt (OpenGL erwartet die erste
// Zeile unten) und als RGBA8 abgelegt.
//
#include <sgl/Skybox.hpp>

#include <sgl/GL.hpp>
#include <sgl/GLState.hpp>
#include <sgl/Image.hpp>
#include <sgl/Log.hpp>
#include <sgl/Window.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace sgl {

using namespace gl;

namespace {
// Reihenfolge wie in GL_TEXTURE_CUBE_MAP_POSITIVE_X..NEGATIVE_Z
constexpr i32 FaceRight = 0;  // +X
constexpr i32 FaceLeft = 1;   // -X
constexpr i32 FaceTop = 2;    // +Y
constexpr i32 FaceBottom = 3; // -Y
constexpr i32 FaceFront = 4;  // +Z
constexpr i32 FaceBack = 5;   // -Z

const char* FaceName(const i32 index) {
    switch (index) {
    case FaceRight:
        return "rechts (+X)";
    case FaceLeft:
        return "links (-X)";
    case FaceTop:
        return "oben (+Y)";
    case FaceBottom:
        return "unten (-Y)";
    case FaceFront:
        return "vorne (+Z)";
    default:
        return "hinten (-Z)";
    }
}

// Standardnamen im Verzeichnis, je Flaeche mehrere Schreibweisen
const std::array<std::array<const char*, 3>, 6> FaceFileNames = {{
    {"right", "px", "posx"},
    {"left", "nx", "negx"},
    {"top", "py", "posy"},
    {"bottom", "ny", "negy"},
    {"front", "pz", "posz"},
    {"back", "nz", "negz"},
}};

const std::array<const char*, 4> Extensions = {".png", ".jpg", ".jpeg", ".tga"};

constexpr const char* SkyboxVertexShader = R"(#version 460 core
out vec2 screenUv;

void main() {
  // Vollbilddreieck direkt aus der Vertexnummer
  const vec2 corners[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));

  screenUv    = corners[gl_VertexID];
  gl_Position = vec4(screenUv, 1.0, 1.0);
}
)";

constexpr const char* SkyboxFragmentShader = R"(#version 460 core
in vec2 screenUv;
out vec4 fragColor;

uniform samplerCube uCubeMap;
uniform mat4        uInverseViewProjection;
uniform vec3        uCameraPosition;
uniform float       uBrightness;
uniform float       uHdrOutput;

void main() {
  // Punkt auf der fernen Ebene in Weltkoordinaten -> Blickrichtung
  vec4 farPoint  = uInverseViewProjection * vec4(screenUv, 1.0, 1.0);
  vec3 direction = normalize((farPoint.xyz / farPoint.w) - uCameraPosition);

  vec3 color = texture(uCubeMap, direction).rgb;

  // sRGB-Bilder fuer Render3d linearisieren; der Tonemap kommt danach.
  if (uHdrOutput > 0.5) color = pow(color, vec3(2.2));

  fragColor = vec4(color * uBrightness, 1.0);
}
)";

bool HasCurrentContext() {
    if (GetCurrentWindow() == nullptr || glCreateTextures == nullptr) {
        SLOGE << "Skybox: kein aktiver OpenGL-Kontext (CreateWindow noetig)";

        return false;
    }

    return true;
}

GLuint CompileStage(const GLenum type, const char* source) {
    const GLuint stage = glCreateShader(type);

    glShaderSource(stage, 1, &source, nullptr);
    glCompileShader(stage);

    GLint compiled = GL_FALSE;

    glGetShaderiv(stage, GL_COMPILE_STATUS, &compiled);

    if (compiled == GL_FALSE) {
        char log[1024] = {0};

        glGetShaderInfoLog(stage, sizeof(log) - 1, nullptr, log);
        SLOGE << "Skybox: Shader laesst sich nicht uebersetzen: " << log;
        glDeleteShader(stage);

        return 0;
    }

    return stage;
}

GLuint BuildProgram() {
    const GLuint vertex = CompileStage(GL_VERTEX_SHADER, SkyboxVertexShader);
    const GLuint fragment = CompileStage(GL_FRAGMENT_SHADER, SkyboxFragmentShader);

    if ((vertex == 0) || (fragment == 0)) {
        if (vertex != 0)
            glDeleteShader(vertex);
        if (fragment != 0)
            glDeleteShader(fragment);

        return 0;
    }

    const GLuint program = glCreateProgram();

    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);

    glDeleteShader(vertex);
    glDeleteShader(fragment);

    GLint linked = GL_FALSE;

    glGetProgramiv(program, GL_LINK_STATUS, &linked);

    if (linked == GL_FALSE) {
        char log[1024] = {0};

        glGetProgramInfoLog(program, sizeof(log) - 1, nullptr, log);
        SLOGE << "Skybox: Programm laesst sich nicht linken: " << log;
        glDeleteProgram(program);

        return 0;
    }

    return program;
}
} // namespace

Skybox::~Skybox() {
    unload();
}

Skybox::Skybox(Skybox&& other) noexcept
    : m_texture(other.m_texture), m_vertexArray(other.m_vertexArray), m_shader(other.m_shader),
      m_size(other.m_size), m_loadedFaces(other.m_loadedFaces), m_brightness(other.m_brightness),
      m_hdrOutput(other.m_hdrOutput) {
    other.m_texture = 0;
    other.m_vertexArray = 0;
    other.m_shader = 0;
    other.m_size = 0;
    other.m_loadedFaces = 0;
}

Skybox& Skybox::operator=(Skybox&& other) noexcept {
    if (this == &other)
        return *this;

    unload();

    m_texture = other.m_texture;
    m_vertexArray = other.m_vertexArray;
    m_shader = other.m_shader;
    m_size = other.m_size;
    m_loadedFaces = other.m_loadedFaces;
    m_brightness = other.m_brightness;
    m_hdrOutput = other.m_hdrOutput;

    other.m_texture = 0;
    other.m_vertexArray = 0;
    other.m_shader = 0;
    other.m_size = 0;
    other.m_loadedFaces = 0;

    return *this;
}

bool Skybox::loadFromFiles(const std::string& right, const std::string& left,
                           const std::string& top, const std::string& bottom,
                           const std::string& front, const std::string& back) {
    if (!HasCurrentContext())
        return false;

    unload();

    const std::array<std::string, 6> files = {right, left, top, bottom, front, back};

    for (i32 face = 0; face < 6; ++face) {
        if (!loadFace(face, files[static_cast<std::size_t>(face)])) {
            unload();

            return false;
        }
    }

    if (!finish()) {
        unload();

        return false;
    }

    return true;
}

bool Skybox::loadFace(const i32 index, const std::string& path) {
    Image image;

    try {
        LoadOptions options;
        options.forceFormat = ImageFormat::Rgba;
        options.flipVertically = false;
        image = ImageIO::Load(path, options);
    } catch (const std::exception& error) {
        SLOGE << "Skybox: Flaeche " << FaceName(index) << " laesst sich nicht laden: " << path
              << " (" << error.what() << ")";

        return false;
    }

    if (image.getWidth() != image.getHeight()) {
        SLOGW << "Skybox: Flaeche " << FaceName(index) << " ist nicht quadratisch ("
              << image.getWidth() << "x" << image.getHeight() << ")";
    }

    // Alle Flaechen muessen gleich gross sein; die erste gibt die Kantenlaenge vor
    if (m_size == 0) {
        m_size = image.getWidth();

        const i32 levels = 1 + static_cast<i32>(std::floor(std::log2(static_cast<f32>(m_size))));

        glCreateTextures(GL_TEXTURE_CUBE_MAP, 1, &m_texture);
        glTextureStorage2D(m_texture, levels, GL_RGBA8, m_size, m_size);
        glTextureParameteri(m_texture, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTextureParameteri(m_texture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTextureParameteri(m_texture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(m_texture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTextureParameteri(m_texture, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    } else if (image.getWidth() != m_size) {
        SLOGW << "Skybox: Flaeche " << FaceName(index) << " hat " << image.getWidth()
              << " px statt " << m_size << " px -- wird verworfen";

        return false;
    }

    // Kein Spiegeln: die Bilder sind so aufgenommen, dass die obere Bildzeile
    // oben bleibt (geprueft an front.png -- hell oben, dunkel unten).
    glTextureSubImage3D(m_texture, 0, 0, 0, index, m_size, m_size, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                        image.getData());

    ++m_loadedFaces;

    return true;
}

bool Skybox::loadFromDirectory(const std::string& directory) {
    const std::string prefix = directory.empty() ? "" : (directory + "/");

    std::array<std::string, 6> paths;
    i32 found = 0;

    for (i32 face = 0; face < 6; ++face) {
        bool located = false;

        for (const char* name : FaceFileNames[static_cast<std::size_t>(face)]) {
            for (const char* extension : Extensions) {
                const std::string candidate = prefix + name + extension;

                std::FILE* file = std::fopen(candidate.c_str(), "rb");

                if (file == nullptr)
                    continue;

                std::fclose(file);

                paths[static_cast<std::size_t>(face)] = candidate;
                located = true;

                break;
            }

            if (located)
                break;
        }

        if (located) {
            ++found;
        } else {
            SLOGW << "Skybox: keine Datei fuer " << FaceName(face) << " in \"" << directory << "\"";
        }
    }

    if (found < 6) {
        SLOGE << "Skybox: nur " << found << " von 6 Flaechen gefunden in \"" << directory << "\"";

        return false;
    }

    return loadFromFiles(paths[0], paths[1], paths[2], paths[3], paths[4], paths[5]);
}

bool Skybox::finish() {
    if (m_loadedFaces < 6)
        return false;

    glGenerateTextureMipmap(m_texture);

    // Naht zwischen den Flaechen glaetten
    SetSeamless(true);

    if (m_shader == 0) {
        m_shader = BuildProgram();

        if (m_shader == 0)
            return false;
    }

    if (m_vertexArray == 0)
        glCreateVertexArrays(1, &m_vertexArray);

    SLOGD << "Skybox geladen: " << m_size << "x" << m_size << " je Flaeche, 6 Flaechen, "
          << (IsSeamless() ? "Naht glaettet" : "Naht sichtbar");

    return true;
}

void Skybox::unload() {
    if (GetCurrentWindow() != nullptr) {
        if (m_texture != 0)
            glDeleteTextures(1, &m_texture);
        if (m_shader != 0)
            glDeleteProgram(m_shader);
        if (m_vertexArray != 0)
            glDeleteVertexArrays(1, &m_vertexArray);
    }

    m_texture = 0;
    m_shader = 0;
    m_vertexArray = 0;
    m_size = 0;
    m_loadedFaces = 0;
}

bool Skybox::isValid() const {
    return (m_texture != 0) && (m_shader != 0) && (m_loadedFaces == 6);
}

void Skybox::setBrightness(const f32 brightness) {
    m_brightness = (brightness < 0.0f) ? 0.0f : brightness;
}

f32 Skybox::brightness() const {
    return m_brightness;
}

void Skybox::setHdrOutput(const bool hdr) {
    m_hdrOutput = hdr;
}

bool Skybox::hdrOutput() const {
    return m_hdrOutput;
}

void Skybox::draw(const mat4& inverseViewProjection, const vec3& cameraPosition) const {
    if (!isValid())
        return;

    GLState& state = GetGLState();
    state.setCapability(GL_DEPTH_TEST, false);
    state.setDepthMask(false);
    state.setCapability(GL_BLEND, false);
    state.setCapability(GL_CULL_FACE, false);
    state.setCapability(GL_TEXTURE_CUBE_MAP_SEAMLESS, true);

    state.useProgram(m_shader);

    glUniformMatrix4fv(glGetUniformLocation(m_shader, "uInverseViewProjection"), 1, GL_FALSE,
                       &inverseViewProjection[0][0]);
    glUniform3f(glGetUniformLocation(m_shader, "uCameraPosition"), cameraPosition.x,
                cameraPosition.y, cameraPosition.z);
    glUniform1f(glGetUniformLocation(m_shader, "uBrightness"), m_brightness);
    glUniform1f(glGetUniformLocation(m_shader, "uHdrOutput"), m_hdrOutput ? 1.0f : 0.0f);
    glUniform1i(glGetUniformLocation(m_shader, "uCubeMap"), 0);

    glBindTextureUnit(0, m_texture);

    state.bindVertexArray(m_vertexArray);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // Programm vor der VAO loesen: die VAO-Attributbelegung darf sich nicht
    // mehr aendern, solange der Shader gebunden ist (sonst Neukompilierung).
    state.useProgram(0);
    state.bindVertexArray(0);
    glBindTextureUnit(0, 0);

    state.setDepthMask(true);
    state.setCapability(GL_DEPTH_TEST, true);
}

void Skybox::SetSeamless(const bool seamless) {
    if (GetCurrentWindow() == nullptr)
        return;

    GetGLState().setCapability(GL_TEXTURE_CUBE_MAP_SEAMLESS, seamless);
}

bool Skybox::IsSeamless() {
    if (GetCurrentWindow() == nullptr)
        return false;

    return glIsEnabled(GL_TEXTURE_CUBE_MAP_SEAMLESS) == GL_TRUE;
}

} // namespace sgl
