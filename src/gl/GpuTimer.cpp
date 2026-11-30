#include <sgl/GpuTimer.hpp>

#include <sgl/Context.hpp>

namespace sgl {

using namespace gl;

GpuTimer::~GpuTimer() { releaseQueries(); }

bool GpuTimer::ensureSupport() {
    if (m_checked) {
        return m_supported;
    }
    m_checked = true;
    m_supported = glGenQueries != nullptr && glDeleteQueries != nullptr &&
                  glQueryCounter != nullptr && glGetQueryObjectui64v != nullptr &&
                  glGetQueryObjectuiv != nullptr;
    if (!m_supported) {
        return false;
    }
    glGenQueries(static_cast<GLsizei>(kSlotCount * 2), m_queries.data());
    return true;
}

bool GpuTimer::begin() {
    if (m_active || !ensureSupport()) {
        return false;
    }

    for (std::size_t offset = 0; offset < kSlotCount; ++offset) {
        const std::size_t slot = (m_next + offset) % kSlotCount;
        if (m_pending[slot]) {
            continue;
        }
        m_activeSlot = slot;
        m_active = true;
        glQueryCounter(m_queries[slot * 2], GL_TIMESTAMP);
        return true;
    }
    return false;
}

void GpuTimer::end() {
    if (!m_active) {
        return;
    }
    glQueryCounter(m_queries[m_activeSlot * 2 + 1], GL_TIMESTAMP);
    m_pending[m_activeSlot] = true;
    m_next = (m_activeSlot + 1) % kSlotCount;
    m_active = false;
}

bool GpuTimer::resolve(f32& milliseconds) noexcept {
    if (!m_checked || !m_supported) {
        return false;
    }

    bool resolved = false;
    for (std::size_t slot = 0; slot < kSlotCount; ++slot) {
        if (!m_pending[slot]) {
            continue;
        }

        GLuint startAvailable = 0;
        GLuint endAvailable = 0;
        glGetQueryObjectuiv(m_queries[slot * 2], GL_QUERY_RESULT_AVAILABLE, &startAvailable);
        glGetQueryObjectuiv(m_queries[slot * 2 + 1], GL_QUERY_RESULT_AVAILABLE, &endAvailable);
        if (startAvailable == 0 || endAvailable == 0) {
            continue;
        }

        GLuint64 start = 0;
        GLuint64 end = 0;
        glGetQueryObjectui64v(m_queries[slot * 2], GL_QUERY_RESULT, &start);
        glGetQueryObjectui64v(m_queries[slot * 2 + 1], GL_QUERY_RESULT, &end);
        m_lastMs = end >= start ? static_cast<f32>(end - start) / 1'000'000.0f : 0.0f;
        m_pending[slot] = false;
        milliseconds = m_lastMs;
        resolved = true;
    }
    return resolved;
}

void GpuTimer::releaseQueries() noexcept {
    if (m_queries[0] == 0 || glDeleteQueries == nullptr) {
        return;
    }
    // Ohne aktuellen Kontext darf nicht gelöscht werden; der Treiber räumt die
    // Objekte beim Kontext-Abbau selbst auf.
    if (GetCurrentWindow() == nullptr) {
        m_queries.fill(0);
        return;
    }
    glDeleteQueries(static_cast<GLsizei>(kSlotCount * 2), m_queries.data());
    m_queries.fill(0);
}

void GpuTimer::reset() noexcept {
    releaseQueries();
    m_pending.fill(false);
    m_next = 0;
    m_activeSlot = 0;
    m_active = false;
    m_checked = false;
    m_supported = false;
    m_lastMs = 0.0f;
}

} // namespace sgl
