#include <sgl/ShaderBackground.hpp>

#include <sgl/Context.hpp>
#include <sgl/GL.hpp>
#include <sgl/GLState.hpp>
#include <sgl/Log.hpp>
#include <sgl/Time.hpp>

namespace sgl {

using namespace gl;

ShaderBackground::~ShaderBackground() {
    unload();
}

ShaderBackground::ShaderBackground(ShaderBackground&& other) noexcept
    : m_shader(std::move(other.m_shader)),
      m_vertexArray(other.m_vertexArray),
      m_hdrOutput(other.m_hdrOutput),
      m_frameCounter(other.m_frameCounter),
      m_lastError(std::move(other.m_lastError)) {
    other.m_vertexArray = 0;
    other.m_frameCounter = 0;
}

ShaderBackground& ShaderBackground::operator=(ShaderBackground&& other) noexcept {
    if (this == &other) {
        return *this;
    }

    unload();

    m_shader = std::move(other.m_shader);
    m_vertexArray = other.m_vertexArray;
    m_hdrOutput = other.m_hdrOutput;
    m_frameCounter = other.m_frameCounter;
    m_lastError = std::move(other.m_lastError);

    other.m_vertexArray = 0;
    other.m_frameCounter = 0;

    return *this;
}

bool ShaderBackground::hasCurrentContext() {
    return GetCurrentWindow() != nullptr && glGenVertexArrays != nullptr &&
           glDeleteVertexArrays != nullptr;
}

bool ShaderBackground::ensureVertexArray() {
    if (m_vertexArray != 0) {
        return true;
    }
    if (!hasCurrentContext()) {
        m_lastError = "ShaderBackground: kein aktiver OpenGL-Kontext";
        return false;
    }

    glGenVertexArrays(1, &m_vertexArray);
    if (m_vertexArray == 0) {
        m_lastError = "ShaderBackground: Vertex-Array konnte nicht angelegt werden";
        return false;
    }
    return true;
}

bool ShaderBackground::createFromSource(const std::string_view fragmentSource,
                                        ShaderSourceOptions options) {
    if (!hasCurrentContext()) {
        m_lastError = "ShaderBackground: kein aktiver OpenGL-Kontext";
        SLOGE << m_lastError;
        return false;
    }

    auto result = Shader::TryFromSource(ShaderStage::Fragment, fragmentSource, std::move(options));
    if (!result) {
        m_lastError = result.error().what();
        SLOGE << "ShaderBackground: Fragment-Shader laesst sich nicht erstellen:\n"
              << m_lastError;
        return false;
    }
    if (!ensureVertexArray()) {
        return false;
    }

    // Erst nach erfolgreichem Aufbau ersetzen: eine alte Fassung bleibt bei
    // einem Fehler aktiv.
    m_shader = std::move(*result);
    m_lastError.clear();
    return true;
}

bool ShaderBackground::createFromFile(const std::filesystem::path& file,
                                      ShaderSourceOptions options) {
    if (!hasCurrentContext()) {
        m_lastError = "ShaderBackground: kein aktiver OpenGL-Kontext";
        SLOGE << m_lastError;
        return false;
    }

    auto result = Shader::TryFromFile(file, std::move(options));
    if (!result) {
        m_lastError = result.error().what();
        SLOGE << "ShaderBackground: Fragment-Shader laesst sich nicht erstellen:\n"
              << m_lastError;
        return false;
    }
    if (!ensureVertexArray()) {
        return false;
    }

    m_shader = std::move(*result);
    m_lastError.clear();
    return true;
}

bool ShaderBackground::reload() {
    if (!m_shader.isValid()) {
        m_lastError = "ShaderBackground: kein gueltiger Shader zum Neuladen";
        return false;
    }

    if (!m_shader.reload()) {
        m_lastError = m_shader.getLastError();
        SLOGE << "ShaderBackground: Neuladen fehlgeschlagen:\n" << m_lastError;
        return false;
    }

    m_lastError.clear();
    return true;
}

void ShaderBackground::unload() {
    if (m_vertexArray != 0) {
        if (hasCurrentContext()) {
            glDeleteVertexArrays(1, &m_vertexArray);
        }
        m_vertexArray = 0;
    }
    m_shader = Shader{};
    m_lastError.clear();
}

void ShaderBackground::draw(const i32 width, const i32 height) const {
    if (!isValid()) {
        return;
    }

    const u32 frame = m_frameCounter++;
    drawImpl(width, height, static_cast<f32>(GetTime()), frame);
}

void ShaderBackground::draw(const i32 width, const i32 height, const f32 time,
                            const u32 frame) const {
    drawImpl(width, height, time, frame);
}

void ShaderBackground::draw(const ivec2& size) const {
    draw(size.x, size.y);
}

void ShaderBackground::draw(const ivec2& size, const f32 time, const u32 frame) const {
    draw(size.x, size.y, time, frame);
}

void ShaderBackground::drawImpl(const i32 width, const i32 height, const f32 time,
                                const u32 frame) const {
    if (!isValid() || width <= 0 || height <= 0 || GetCurrentWindow() == nullptr) {
        return;
    }

    GLState& state = GetGLState();

    // Der Cache könnte durch fremden GL-Code veraltet sein. Vor dem Sichern
    // der Zustände einmal invalidieren, damit alle Setter wirklich ausgeführt
    // werden und die Abfragen den Treiberzustand liefern.
    state.invalidate();

    GLint previousProgram = 0;
    GLint previousVertexArray = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVertexArray);

    const bool previousDepthTest = state.queryCapability(GL_DEPTH_TEST);
    const bool previousBlend = state.queryCapability(GL_BLEND);
    const bool previousCullFace = state.queryCapability(GL_CULL_FACE);

    GLboolean previousDepthMask = GL_TRUE;
    glGetBooleanv(GL_DEPTH_WRITEMASK, &previousDepthMask);

    state.setCapability(GL_DEPTH_TEST, false);
    state.setDepthMask(false);
    state.setCapability(GL_BLEND, false);
    state.setCapability(GL_CULL_FACE, false);
    state.bindVertexArray(m_vertexArray);

    m_shader.use();
    m_shader.setUniform("uResolution", vec2(static_cast<f32>(width), static_cast<f32>(height)));
    m_shader.setUniform("uTime", time);
    m_shader.setUniform("uFrame", static_cast<i32>(frame));
    m_shader.setUniform("uHdrOutput", m_hdrOutput ? 1.0f : 0.0f);

    glDrawArrays(GL_TRIANGLES, 0, 3);

    // Programm vor der VAO loesen, damit das Umschalten der Attributbelegung
    // keine Shader-Neukompilierung ausloest.
    state.useProgram(static_cast<GLuint>(previousProgram));
    state.bindVertexArray(static_cast<GLuint>(previousVertexArray));
    state.setCapability(GL_DEPTH_TEST, previousDepthTest);
    state.setCapability(GL_BLEND, previousBlend);
    state.setCapability(GL_CULL_FACE, previousCullFace);
    state.setDepthMask(previousDepthMask != GL_FALSE);
}

}  // namespace sgl
