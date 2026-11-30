#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · GLState
//
// Zentraler Cache für häufige OpenGL-Zustände. Redundante State-Aufrufe (z. B.
// glEnable(GL_BLEND) in jedem Pass) werden unterdrückt und gezählt.
//
//   sgl::GLState& state = sgl::GetGLState();
//   state.setCapability(GL_BLEND, true);
//   state.setBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
//
// Wichtig: Der Cache geht davon aus, dass der Zustand nur über GLState (oder
// die sgl-Renderer) geändert wird. Nach direktem GL-Code muss
// state.invalidate() aufgerufen werden. GL-Zustand ist pro Kontext/Thread.
// ─────────────────────────────────────────────────────────────────────────────

#include <array>
#include <cstddef>

#include "GL.hpp"
#include "Types.hpp"

namespace sgl {

struct PipelineState {
    bool   depthTest{true};
    bool   depthWrite{true};
    GLenum depthFunc{GL_LEQUAL};
    bool   blend{false};
    GLenum blendSource{GL_SRC_ALPHA};
    GLenum blendDestination{GL_ONE_MINUS_SRC_ALPHA};
    bool   cullFace{false};
    GLenum cullMode{GL_BACK};
};

struct GLStateStats {
    u32 stateChanges{0};   // tatsächlich ausgeführte GL-Aufrufe
    u32 redundantCalls{0}; // unterdrückte, weil bereits gesetzt
    u32 programSwitches{0};
    u32 vertexArraySwitches{0};
    u32 bufferBinds{0};
    u32 textureBinds{0};

    void reset() noexcept { *this = {}; }
};

class GLState {
public:
    GLState() = default;

    GLState(const GLState&) = delete;
    GLState& operator=(const GLState&) = delete;

    // ── Capabilities ────────────────────────────────────────────────────────
    void enable(GLenum capability);
    void disable(GLenum capability);
    void setCapability(GLenum capability, bool enabled);

    // Liefert den gecachten Zustand. Unbekannt gilt als deaktiviert; für den
    // echten Treiberzustand queryCapability() verwenden.
    [[nodiscard]] bool isEnabled(GLenum capability) const noexcept;
    // Fragt den Treiber ab und aktualisiert den Cache.
    [[nodiscard]] bool queryCapability(GLenum capability) noexcept;

    // ── Feste Zustände ──────────────────────────────────────────────────────
    void setBlendFunc(GLenum source, GLenum destination);
    void setDepthFunc(GLenum function);
    void setDepthMask(bool enabled);
    void setCullFace(GLenum mode);
    void setViewport(i32 x, i32 y, i32 width, i32 height);

    // Setzt eine komplette Pipeline; redundante Einzelzustaende werden weiterhin
    // vom Cache unterdrueckt.
    void applyPipeline(const PipelineState& pipeline);

    // ── Objektbindungen ─────────────────────────────────────────────────────
    void useProgram(GLuint program);
    void bindVertexArray(GLuint array);
    void bindBuffer(GLenum target, GLuint buffer);
    void setActiveTexture(u32 unit);
    void bindTexture(GLenum target, GLuint texture, u32 unit = 0);

    [[nodiscard]] bool isProgramKnown() const noexcept { return m_programValid; }
    [[nodiscard]] GLuint getProgram() const noexcept { return m_program; }

    // ── Cache-Verwaltung ────────────────────────────────────────────────────
    // Cache verwerfen, z. B. nach direktem GL-Code oder Kontextwechsel.
    void invalidate() noexcept;
    void resetStats() noexcept { m_stats.reset(); }

    [[nodiscard]] const GLStateStats& getStats() const noexcept { return m_stats; }

private:
    enum class CapabilityState : u8 {
        Unknown,
        Enabled,
        Disabled,
    };

    static constexpr std::size_t kCapabilityCount = 13;

    [[nodiscard]] static std::size_t capabilityIndex(GLenum capability) noexcept;

    GLStateStats m_stats{};

    std::array<CapabilityState, kCapabilityCount> m_capabilities{};

    GLuint m_program{0};
    bool m_programValid{false};
    GLuint m_vertexArray{0};
    bool m_vertexArrayValid{false};

    GLuint m_depthFunc{0};
    bool m_depthFuncValid{false};
    bool m_depthMask{true};
    bool m_depthMaskValid{false};
    GLenum m_blendSource{0};
    GLenum m_blendDestination{0};
    bool m_blendValid{false};
    GLenum m_cullFace{0};
    bool m_cullFaceValid{false};

    std::array<i32, 4> m_viewport{};
    bool m_viewportValid{false};

    u32 m_activeTexture{0};
    bool m_activeTextureValid{false};
};

// Pro Thread (und damit pro aktuellem GL-Kontext) ein Cache.
[[nodiscard]] GLState& GetGLState();

} // namespace sgl
