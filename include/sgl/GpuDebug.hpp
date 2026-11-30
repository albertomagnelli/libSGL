#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · GpuDebug
//
// Benannte Debug-Gruppen und Objekt-Labels für RenderDoc, Nsight, apitrace und
// den GL-Debug-Callback. Auf Kontexten ohne glPushDebugGroup/glObjectLabel
// (z. B. OpenGL 4.1 auf macOS) sind alle Helfer No-Ops.
//
//   {
//       sgl::GpuDebugScope scope("Shadow-Pass");
//       // ... zeichnen ...
//   }
// ─────────────────────────────────────────────────────────────────────────────

#include <string_view>

#include "GL.hpp"

namespace sgl {

class GpuDebugScope {
public:
    explicit GpuDebugScope(const std::string_view name) {
        if (gl::glPushDebugGroup == nullptr || name.empty()) {
            return;
        }
        gl::glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, static_cast<GLsizei>(name.size()),
                             name.data());
        m_active = true;
    }

    ~GpuDebugScope() {
        if (m_active && gl::glPopDebugGroup != nullptr) {
            gl::glPopDebugGroup();
        }
    }

    GpuDebugScope(const GpuDebugScope&) = delete;
    GpuDebugScope& operator=(const GpuDebugScope&) = delete;
    GpuDebugScope(GpuDebugScope&&) = delete;
    GpuDebugScope& operator=(GpuDebugScope&&) = delete;

private:
    bool m_active{false};
};

inline void SetGpuObjectLabel(const GLenum identifier, const GLuint name,
                              const std::string_view label) {
    if (gl::glObjectLabel == nullptr || name == 0 || label.empty()) {
        return;
    }
    gl::glObjectLabel(identifier, name, static_cast<GLsizei>(label.size()), label.data());
}

} // namespace sgl
