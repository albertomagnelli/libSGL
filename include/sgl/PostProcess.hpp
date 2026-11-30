#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · PostProcess
//
// Post-Processing-Kette für HDR-Ziele: Tonemapping, Bloom, Vignette und
// CRT-Effekte. Die Pipeline zeichnet in den aktuell gebundenen Draw-Framebuffer
// und den aktuellen Viewport.
//
//   sgl::PostProcessSettings post;
//   post.exposure = 1.2f;
//   post.bloom.enabled = true;
//   post.vignette.intensity = 0.35f;
//
//   sgl::Framebuffer target(width, height, {.isDepth = false, .isHdr = true});
//   // ... Szene in target rendern ...
//   sgl::Framebuffer::BindDefault();
//   glViewport(0, 0, width, height);
//   pipeline.apply(target.getColorTexture(0), post);
//
// Die Pipeline hält ihre Zwischenziele pro Kontext und passt sie automatisch an
// die Quellgröße an. Bei fehlendem HDR-Support wird auf RGBA8 zurückgefallen.
// ─────────────────────────────────────────────────────────────────────────────

#include <memory>

#include "GL.hpp"
#include "Types.hpp"

namespace sgl {

class Texture2d;

enum class ToneMapMode : u8 {
    None,
    Reinhard,
    Aces,
};

[[nodiscard]] const char* ToString(ToneMapMode mode) noexcept;

struct BloomSettings {
    bool enabled{true};
    f32 threshold{1.0f};
    f32 softKnee{0.5f};
    f32 intensity{0.6f};
    f32 radius{1.0f};  // in Texeln des Zwischenziels
    i32 iterations{1}; // zusätzliche Blur-Durchläufe
};

struct VignetteSettings {
    f32 intensity{0.0f};
    f32 smoothness{0.35f};
};

struct CrtSettings {
    f32 scanlines{0.0f};
    f32 curvature{0.0f};
};

struct PostProcessSettings {
    ToneMapMode toneMap{ToneMapMode::Reinhard};
    f32 exposure{1.0f};
    BloomSettings bloom{};
    VignetteSettings vignette{};
    CrtSettings crt{};
    bool outputSrgb{true};
};

struct PostProcessStats {
    u32 passes{0};
    u32 drawCalls{0};
    i32 bloomSteps{0};
    bool hdr{false};
    f32 gpuTimeMs{0.0f};
};

class PostPipeline {
public:
    PostPipeline();
    ~PostPipeline();

    PostPipeline(const PostPipeline&) = delete;
    PostPipeline& operator=(const PostPipeline&) = delete;
    PostPipeline(PostPipeline&&) noexcept;
    PostPipeline& operator=(PostPipeline&&) noexcept;

    // Zeichnet in den aktuell gebundenen Draw-Framebuffer und Viewport.
    // sourceTexture muss ein linear gesampeltes HDR-Bild sein.
    void apply(GLuint sourceTexture, i32 width, i32 height,
               const PostProcessSettings& settings = {});
    void apply(const Texture2d& source, const PostProcessSettings& settings = {});

    [[nodiscard]] bool isReady() const noexcept;
    [[nodiscard]] bool isHdr() const noexcept;
    [[nodiscard]] const PostProcessStats& getStats() const noexcept;

    // Explizit freigeben; muss vor dem Schließen des GL-Kontexts passieren.
    void reset() noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace sgl
