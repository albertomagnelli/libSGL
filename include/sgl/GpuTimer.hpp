#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · GpuTimer
//
// Misst die GPU-Zeit eines Passes über GL_TIME_ELAPSED-Queries. Ergebnisse
// werden mit 1–3 Frames Verzögerung ohne glFinish() abgeholt, damit der
// Render-Thread nicht blockiert. Ohne Query-Unterstützung (z. B. GLES) sind
// begin()/end() No-Ops und resolve() liefert false.
//
//   static sgl::GpuTimer timer;
//   timer.begin();
//   // ... zeichnen ...
//   timer.end();
//   float ms = 0.0f;
//   timer.resolve(ms);   // true, sobald ein neues Ergebnis vorliegt
// ─────────────────────────────────────────────────────────────────────────────

#include <array>
#include <cstddef>

#include "GL.hpp"
#include "Types.hpp"

namespace sgl {

class GpuTimer {
public:
    GpuTimer() = default;
    ~GpuTimer();

    GpuTimer(const GpuTimer&) = delete;
    GpuTimer& operator=(const GpuTimer&) = delete;
    GpuTimer(GpuTimer&&) = delete;
    GpuTimer& operator=(GpuTimer&&) = delete;

    // Startet eine Messung. false, wenn bereits aktiv oder nicht unterstützt.
    bool begin();
    void end();

    // Holt ein fertiges Ergebnis ab. true, wenn milliseconds aktualisiert wurde.
    bool resolve(f32& milliseconds) noexcept;

    [[nodiscard]] bool isSupported() const noexcept { return m_checked && m_supported; }
    [[nodiscard]] bool isActive() const noexcept { return m_active; }
    [[nodiscard]] f32 getLastMilliseconds() const noexcept { return m_lastMs; }

    void reset() noexcept;

private:
    static constexpr std::size_t kQueryCount = 4;

    void releaseQueries() noexcept;
    bool ensureSupport();

    std::array<GLuint, kQueryCount> m_queries{};
    std::array<bool, kQueryCount> m_pending{};
    std::size_t m_next{0};
    std::size_t m_activeSlot{0};
    bool m_active{false};
    bool m_checked{false};
    bool m_supported{false};
    f32 m_lastMs{0.0f};
};

} // namespace sgl
