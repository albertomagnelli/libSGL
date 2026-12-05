#include <sgl/engine/FrameGraph.hpp>

namespace sgl::engine {

void FrameGraph::beginFrame(const Render3dSettings& settings) {
    if (m_active) return;

    m_settings = settings;
    if (settings.shaderBackground != nullptr) {
        m_shaderBackground = settings.shaderBackground;
    }
    m_settings.shaderBackground = m_shaderBackground;
    m_postProcess = settings.postProcess;
    m_postProcessEnabled = settings.usePostProcess;
    m_batches3d.clear();
    m_batches2d.clear();
    m_active = true;
}

void FrameGraph::submit3d(const Batch3d& batch) {
    if (!m_active) return;
    m_batches3d.push_back(&batch);
}

void FrameGraph::submit2d(const Batch2d& batch, const mat3& transform) {
    if (!m_active) return;
    m_batches2d.emplace_back(&batch, transform);
}

void FrameGraph::setSettings(const Render3dSettings& settings) noexcept {
    if (!m_active) return;
    m_settings = settings;
    if (settings.shaderBackground != nullptr) {
        m_shaderBackground = settings.shaderBackground;
    }
    m_settings.shaderBackground = m_shaderBackground;
    m_postProcess = settings.postProcess;
    m_postProcessEnabled = settings.usePostProcess;
}

void FrameGraph::setShaderBackground(const ShaderBackground* background) noexcept {
    m_shaderBackground = background;
    if (m_active) {
        m_settings.shaderBackground = background;
    }
}

void FrameGraph::setPostProcess(const PostProcessSettings& settings) noexcept {
    m_postProcess = settings;
    m_postProcessEnabled = true;
    if (m_active) {
        m_settings.postProcess = m_postProcess;
        m_settings.usePostProcess = true;
    }
}

void FrameGraph::setPostProcessEnabled(const bool enabled) noexcept {
    m_postProcessEnabled = enabled;
    if (m_active) m_settings.usePostProcess = enabled;
}

void FrameGraph::endFrame() {
    if (!m_active) return;

    m_settings.postProcess = m_postProcess;
    m_settings.usePostProcess = m_postProcessEnabled;
    m_settings.shaderBackground = m_shaderBackground;

    BeginFrame3d(m_settings);
    for (const Batch3d* batch : m_batches3d) {
        if (batch != nullptr) SubmitBatch3d(*batch);
    }
    EndFrame3d();

    for (const auto& [batch, transform] : m_batches2d) {
        if (batch == nullptr) continue;
        BeginRender2d(const_cast<Batch2d*>(batch), transform);
        EndRender2d();
    }

    m_batches3d.clear();
    m_batches2d.clear();
    m_active = false;
}

}  // namespace sgl::engine
