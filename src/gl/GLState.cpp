#include <sgl/GLState.hpp>

namespace sgl {

using namespace gl;

namespace {

constexpr std::size_t kInvalidIndex = static_cast<std::size_t>(-1);

} // namespace

std::size_t GLState::capabilityIndex(const GLenum capability) noexcept {
    switch (capability) {
    case GL_BLEND:
        return 0;
    case GL_DEPTH_TEST:
        return 1;
    case GL_CULL_FACE:
        return 2;
    case GL_SCISSOR_TEST:
        return 3;
    case GL_MULTISAMPLE:
        return 4;
    case GL_STENCIL_TEST:
        return 5;
    case GL_POLYGON_OFFSET_FILL:
        return 6;
    case GL_DEPTH_CLAMP:
        return 7;
    case GL_FRAMEBUFFER_SRGB:
        return 8;
    case GL_PROGRAM_POINT_SIZE:
        return 9;
    case GL_SAMPLE_SHADING:
        return 10;
    case GL_PRIMITIVE_RESTART:
        return 11;
    case GL_TEXTURE_CUBE_MAP_SEAMLESS:
        return 12;
    default:
        return kInvalidIndex;
    }
}

void GLState::enable(const GLenum capability) {
    setCapability(capability, true);
}

void GLState::disable(const GLenum capability) {
    setCapability(capability, false);
}

void GLState::setCapability(const GLenum capability, const bool enabled) {
    const std::size_t index = capabilityIndex(capability);
    if (index == kInvalidIndex) {
        if (enabled) {
            glEnable(capability);
        } else {
            glDisable(capability);
        }
        ++m_stats.stateChanges;
        return;
    }

    const CapabilityState desired = enabled ? CapabilityState::Enabled : CapabilityState::Disabled;
    if (m_capabilities[index] == desired) {
        ++m_stats.redundantCalls;
        return;
    }

    if (enabled) {
        glEnable(capability);
    } else {
        glDisable(capability);
    }
    m_capabilities[index] = desired;
    ++m_stats.stateChanges;
}

bool GLState::isEnabled(const GLenum capability) const noexcept {
    const std::size_t index = capabilityIndex(capability);
    return index != kInvalidIndex && m_capabilities[index] == CapabilityState::Enabled;
}

bool GLState::queryCapability(const GLenum capability) noexcept {
    if (glIsEnabled == nullptr) {
        return false;
    }
    const GLboolean enabled = glIsEnabled(capability);
    const std::size_t index = capabilityIndex(capability);
    if (index != kInvalidIndex) {
        m_capabilities[index] =
            enabled == GL_TRUE ? CapabilityState::Enabled : CapabilityState::Disabled;
    }
    return enabled == GL_TRUE;
}

void GLState::setBlendFunc(const GLenum source, const GLenum destination) {
    if (m_blendValid && m_blendSource == source && m_blendDestination == destination) {
        ++m_stats.redundantCalls;
        return;
    }
    glBlendFunc(source, destination);
    m_blendSource = source;
    m_blendDestination = destination;
    m_blendValid = true;
    ++m_stats.stateChanges;
}

void GLState::setDepthFunc(const GLenum function) {
    if (m_depthFuncValid && m_depthFunc == function) {
        ++m_stats.redundantCalls;
        return;
    }
    glDepthFunc(function);
    m_depthFunc = function;
    m_depthFuncValid = true;
    ++m_stats.stateChanges;
}

void GLState::setDepthMask(const bool enabled) {
    if (m_depthMaskValid && m_depthMask == enabled) {
        ++m_stats.redundantCalls;
        return;
    }
    glDepthMask(enabled ? GL_TRUE : GL_FALSE);
    m_depthMask = enabled;
    m_depthMaskValid = true;
    ++m_stats.stateChanges;
}

void GLState::applyPipeline(const PipelineState& pipeline) {
    setCapability(GL_DEPTH_TEST, pipeline.depthTest);
    if (pipeline.depthTest) {
        setDepthFunc(pipeline.depthFunc);
        setDepthMask(pipeline.depthWrite);
    }
    setCapability(GL_BLEND, pipeline.blend);
    if (pipeline.blend) {
        setBlendFunc(pipeline.blendSource, pipeline.blendDestination);
    }
    setCapability(GL_CULL_FACE, pipeline.cullFace);
    if (pipeline.cullFace) {
        setCullFace(pipeline.cullMode);
    }
}

void GLState::setCullFace(const GLenum mode) {
    if (m_cullFaceValid && m_cullFace == mode) {
        ++m_stats.redundantCalls;
        return;
    }
    glCullFace(mode);
    m_cullFace = mode;
    m_cullFaceValid = true;
    ++m_stats.stateChanges;
}

void GLState::setViewport(const i32 x, const i32 y, const i32 width, const i32 height) {
    if (m_viewportValid && m_viewport[0] == x && m_viewport[1] == y && m_viewport[2] == width &&
        m_viewport[3] == height) {
        ++m_stats.redundantCalls;
        return;
    }
    glViewport(x, y, width, height);
    m_viewport = {x, y, width, height};
    m_viewportValid = true;
    ++m_stats.stateChanges;
}

void GLState::useProgram(const GLuint program) {
    if (m_programValid && m_program == program) {
        ++m_stats.redundantCalls;
        return;
    }
    glUseProgram(program);
    m_program = program;
    m_programValid = true;
    ++m_stats.programSwitches;
    ++m_stats.stateChanges;
}

void GLState::bindVertexArray(const GLuint array) {
    if (m_vertexArrayValid && m_vertexArray == array) {
        ++m_stats.redundantCalls;
        return;
    }
    glBindVertexArray(array);
    m_vertexArray = array;
    m_vertexArrayValid = true;
    ++m_stats.vertexArraySwitches;
    ++m_stats.stateChanges;
}

void GLState::bindBuffer(const GLenum target, const GLuint buffer) {
    glBindBuffer(target, buffer);
    ++m_stats.bufferBinds;
    ++m_stats.stateChanges;
}

void GLState::setActiveTexture(const u32 unit) {
    if (m_activeTextureValid && m_activeTexture == unit) {
        ++m_stats.redundantCalls;
        return;
    }
    glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
    m_activeTexture = unit;
    m_activeTextureValid = true;
    ++m_stats.stateChanges;
}

void GLState::bindTexture(const GLenum target, const GLuint texture, const u32 unit) {
    setActiveTexture(unit);
    glBindTexture(target, texture);
    ++m_stats.textureBinds;
    ++m_stats.stateChanges;
}

void GLState::invalidate() noexcept {
    m_capabilities.fill(CapabilityState::Unknown);
    m_programValid = false;
    m_vertexArrayValid = false;
    m_depthFuncValid = false;
    m_depthMaskValid = false;
    m_blendValid = false;
    m_cullFaceValid = false;
    m_viewportValid = false;
    m_activeTextureValid = false;
}

GLState& GetGLState() {
    thread_local GLState state;
    return state;
}

} // namespace sgl
