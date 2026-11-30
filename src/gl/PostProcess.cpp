#include <sgl/PostProcess.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

#include <sgl/Context.hpp>
#include <sgl/Framebuffer.hpp>
#include <sgl/GLState.hpp>
#include <sgl/GpuTimer.hpp>
#include <sgl/Log.hpp>
#include <sgl/Shader.hpp>
#include <sgl/Texture.hpp>
#include <sgl/Window.hpp>

namespace sgl {

using namespace gl;

namespace {

const char* const kFullscreenVertex = R"(
out vec2 vUv;
void main() {
    vec2 positions[3] = vec2[](
        vec2(-1.0, -1.0),
        vec2( 3.0, -1.0),
        vec2(-1.0,  3.0)
    );
    vec2 position = positions[gl_VertexID];
    vUv = position * 0.5 + 0.5;
    gl_Position = vec4(position, 0.0, 1.0);
}
)";

const char* const kThresholdFragment = R"(
in vec2 vUv;
out vec4 fragColor;

uniform sampler2D uSource;
uniform float uThreshold;
uniform float uSoftKnee;

void main() {
    vec3 color = texture(uSource, vUv).rgb;
    float brightness = max(color.r, max(color.g, color.b));
    float knee = max(uThreshold * uSoftKnee, 1e-5);
    float soft = clamp(brightness - uThreshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee);
    float contribution = max(soft, brightness - uThreshold) / max(brightness, 1e-5);
    fragColor = vec4(color * contribution, 1.0);
}
)";

const char* const kBlurFragment = R"(
in vec2 vUv;
out vec4 fragColor;

uniform sampler2D uSource;
uniform vec2 uDirection;

const float kWeights[5] = float[](
    0.2270270270, 0.1945945946, 0.1216216216, 0.0540540541, 0.0162162162
);

void main() {
    vec3 color = texture(uSource, vUv).rgb * kWeights[0];
    for (int i = 1; i < 5; ++i) {
        vec2 offset = uDirection * float(i);
        color += texture(uSource, vUv + offset).rgb * kWeights[i];
        color += texture(uSource, vUv - offset).rgb * kWeights[i];
    }
    fragColor = vec4(color, 1.0);
}
)";

const char* const kCompositeFragment = R"(
in vec2 vUv;
out vec4 fragColor;

uniform sampler2D uSource;
uniform sampler2D uBloom;
uniform bool uUseBloom;
uniform float uBloomIntensity;
uniform int uToneMap;
uniform float uExposure;
uniform float uVignette;
uniform float uVignetteSmoothness;
uniform float uScanlines;
uniform float uCurvature;
uniform bool uOutputSrgb;
uniform vec2 uResolution;

vec3 ApplyToneMap(vec3 color) {
    if (uToneMap == 1) {
        return color / (color + vec3(1.0));
    }
    if (uToneMap == 2) {
        const float a = 2.51;
        const float b = 0.03;
        const float c = 2.43;
        const float d = 0.59;
        const float e = 0.14;
        return clamp((color * (a * color + b)) / (color * (c * color + d) + e),
                     0.0, 1.0);
    }
    return color;
}

void main() {
    vec2 uv = vUv;
    if (uCurvature > 0.0) {
        vec2 centered = uv * 2.0 - 1.0;
        float radiusSquared = dot(centered, centered);
        uv = centered * (1.0 + uCurvature * 0.15 * radiusSquared) * 0.5 + 0.5;
        if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
            fragColor = vec4(0.0, 0.0, 0.0, 1.0);
            return;
        }
    }

    vec3 color = texture(uSource, uv).rgb * uExposure;
    if (uUseBloom) {
        color += texture(uBloom, uv).rgb * uBloomIntensity;
    }
    color = ApplyToneMap(color);
    if (uOutputSrgb) {
        color = pow(max(color, vec3(0.0)), vec3(1.0 / 2.2));
    }

    if (uVignette > 0.0) {
        float distanceFromCenter = length(uv - vec2(0.5));
        float outer = mix(0.6, 1.0, clamp(uVignetteSmoothness, 0.0, 1.0));
        color *= 1.0 - uVignette * smoothstep(0.25, outer, distanceFromCenter);
    }

    if (uScanlines > 0.0) {
        float line = 0.5 + 0.5 * sin(uv.y * uResolution.y * 3.14159265 * 2.0);
        color *= 1.0 - uScanlines * 0.4 * (1.0 - line);
    }

    fragColor = vec4(color, 1.0);
}
)";

std::string BuildProgram(const char* fragment) {
    std::string source;
    source.reserve(4096);
    source += "#pragma stage vertex\n";
    source += kFullscreenVertex;
    source += "#pragma stage fragment\n";
    source += fragment;
    return source;
}

} // namespace

const char* ToString(const ToneMapMode mode) noexcept {
    switch (mode) {
    case ToneMapMode::None:
        return "None";
    case ToneMapMode::Reinhard:
        return "Reinhard";
    case ToneMapMode::Aces:
        return "ACES";
    }
    return "None";
}

struct PostPipeline::Impl {
    u64 contextId{0};
    i32 width{0};
    i32 height{0};
    bool ready{false};
    bool hdr{false};
    GLuint vertexArray{0};
    Framebuffer bloomA;
    Framebuffer bloomB;
    Shader threshold;
    Shader blur;
    Shader composite;
    GpuTimer timer;
    PostProcessStats stats{};
};

namespace {

bool CreateBloomTarget(Framebuffer& target, const i32 width, const i32 height, const bool hdr) {
    FramebufferOptions options;
    options.isDepth = false;
    options.isHdr = hdr;
    try {
        target = Framebuffer(width, height, options);
    } catch (const std::exception& error) {
        if (hdr) {
            return false;
        }
        SLOGW << "PostProcess: Bloom-Ziel konnte nicht angelegt werden: " << error.what();
        return false;
    }
    if (!target.isValid() || !target.isComplete()) {
        return false;
    }
    return true;
}

} // namespace

PostPipeline::PostPipeline() = default;

PostPipeline::~PostPipeline() = default;

PostPipeline::PostPipeline(PostPipeline&&) noexcept = default;

PostPipeline& PostPipeline::operator=(PostPipeline&&) noexcept = default;

bool PostPipeline::isReady() const noexcept {
    return m_impl != nullptr && m_impl->ready;
}

bool PostPipeline::isHdr() const noexcept {
    return m_impl != nullptr && m_impl->hdr;
}

const PostProcessStats& PostPipeline::getStats() const noexcept {
    static const PostProcessStats empty;
    return m_impl != nullptr ? m_impl->stats : empty;
}

void PostPipeline::reset() noexcept {
    m_impl.reset();
}

void PostPipeline::apply(const Texture2d& source, const PostProcessSettings& settings) {
    apply(source.getId(), source.getWidth(), source.getHeight(), settings);
}

void PostPipeline::apply(const GLuint sourceTexture, const i32 width, const i32 height,
                         const PostProcessSettings& settings) {
    if (sourceTexture == 0 || width <= 0 || height <= 0) {
        return;
    }

    Window* window = GetCurrentWindow();
    if (window == nullptr) {
        SLOGW << "PostProcess: kein aktiver OpenGL-Kontext";
        return;
    }

    const u64 contextId = window->getWindowId();
    if (m_impl != nullptr && m_impl->contextId != contextId) {
        // Der alte Kontext ist weg; dessen GL-Namen dürfen im neuen Kontext
        // nicht gelöscht werden. Der Treiber räumt sie beim Kontextabbau auf.
        m_impl.release();
        m_impl = nullptr;
    }
    if (m_impl == nullptr) {
        m_impl = std::make_unique<Impl>();
        m_impl->contextId = contextId;
    }

    Impl& impl = *m_impl;
    const bool resized = impl.width != width || impl.height != height;
    if (!impl.ready || resized) {
        if (impl.vertexArray == 0) {
            glGenVertexArrays(1, &impl.vertexArray);
        }

        if (!impl.threshold.isValid()) {
            ShaderSourceOptions options;
            options.version = 330;
            impl.threshold = Shader::FromSource(BuildProgram(kThresholdFragment), options);
            impl.blur = Shader::FromSource(BuildProgram(kBlurFragment), options);
            impl.composite = Shader::FromSource(BuildProgram(kCompositeFragment), options);
            if (!impl.threshold.isValid() || !impl.blur.isValid() || !impl.composite.isValid()) {
                SLOGW << "PostProcess: Shader konnten nicht erstellt werden";
                impl.ready = false;
                return;
            }
        }

        const i32 bloomWidth = std::max(width / 2, 1);
        const i32 bloomHeight = std::max(height / 2, 1);
        const bool hdr = CreateBloomTarget(impl.bloomA, bloomWidth, bloomHeight, true) &&
                         CreateBloomTarget(impl.bloomB, bloomWidth, bloomHeight, true);
        impl.hdr = hdr;
        if (!hdr) {
            if (!CreateBloomTarget(impl.bloomA, bloomWidth, bloomHeight, false) ||
                !CreateBloomTarget(impl.bloomB, bloomWidth, bloomHeight, false)) {
                SLOGW << "PostProcess: Bloom-Zwischenziele konnten nicht angelegt werden";
                impl.ready = false;
                return;
            }
        }

        impl.width = width;
        impl.height = height;
        impl.ready = true;
    }

    GLint savedViewport[4] = {};
    glGetIntegerv(GL_VIEWPORT, savedViewport);
    GLint savedDraw = 0;
    GLint savedRead = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &savedDraw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &savedRead);

    GLState& state = GetGLState();
    state.setCapability(GL_DEPTH_TEST, false);
    state.setCapability(GL_BLEND, false);
    state.setCapability(GL_CULL_FACE, false);
    state.bindVertexArray(impl.vertexArray);

    PostProcessStats stats;
    stats.hdr = impl.hdr;

    const bool timed = impl.timer.begin();
    const bool bloom = settings.bloom.enabled;
    const i32 blurPasses = bloom ? std::max(settings.bloom.iterations, 1) : 0;

    if (bloom) {
        const i32 bloomWidth = impl.bloomA.getWidth();
        const i32 bloomHeight = impl.bloomA.getHeight();

        glBindFramebuffer(GL_FRAMEBUFFER, impl.bloomA.getId());
        state.setViewport(0, 0, bloomWidth, bloomHeight);
        impl.bloomA.clear(Color{0, 0, 0, 255});

        impl.threshold.use();
        state.bindTexture(GL_TEXTURE_2D, sourceTexture, 0);
        impl.threshold.setUniform("uSource", 0);
        impl.threshold.setUniform("uThreshold", std::max(settings.bloom.threshold, 0.0f));
        impl.threshold.setUniform("uSoftKnee", std::clamp(settings.bloom.softKnee, 0.0f, 1.0f));
        glDrawArrays(GL_TRIANGLES, 0, 3);
        ++stats.passes;
        ++stats.drawCalls;

        impl.blur.use();
        impl.blur.setUniform("uSource", 0);
        for (i32 pass = 0; pass < blurPasses; ++pass) {
            const f32 radius = std::max(settings.bloom.radius, 0.5f);

            glBindFramebuffer(GL_FRAMEBUFFER, impl.bloomB.getId());
            impl.bloomB.clear(Color{0, 0, 0, 255});
            state.bindTexture(GL_TEXTURE_2D, impl.bloomA.getColorTexture(0).getId(), 0);
            impl.blur.setUniform("uDirection", vec2(radius / static_cast<f32>(bloomWidth), 0.0f));
            glDrawArrays(GL_TRIANGLES, 0, 3);
            ++stats.passes;
            ++stats.drawCalls;

            glBindFramebuffer(GL_FRAMEBUFFER, impl.bloomA.getId());
            impl.bloomA.clear(Color{0, 0, 0, 255});
            state.bindTexture(GL_TEXTURE_2D, impl.bloomB.getColorTexture(0).getId(), 0);
            impl.blur.setUniform("uDirection", vec2(0.0f, radius / static_cast<f32>(bloomHeight)));
            glDrawArrays(GL_TRIANGLES, 0, 3);
            ++stats.passes;
            ++stats.drawCalls;
        }
        stats.bloomSteps = blurPasses * 2;
    }

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, savedDraw);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, savedRead);
    state.setViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);

    impl.composite.use();
    state.bindTexture(GL_TEXTURE_2D, sourceTexture, 0);
    impl.composite.setUniform("uSource", 0);
    if (bloom) {
        state.bindTexture(GL_TEXTURE_2D, impl.bloomA.getColorTexture(0).getId(), 1);
        impl.composite.setUniform("uBloom", 1);
    }
    impl.composite.setUniform("uUseBloom", bloom);
    impl.composite.setUniform("uBloomIntensity", std::max(settings.bloom.intensity, 0.0f));
    impl.composite.setUniform("uToneMap", static_cast<i32>(settings.toneMap));
    impl.composite.setUniform("uExposure", std::max(settings.exposure, 0.0f));
    impl.composite.setUniform("uVignette", std::clamp(settings.vignette.intensity, 0.0f, 1.0f));
    impl.composite.setUniform("uVignetteSmoothness",
                              std::clamp(settings.vignette.smoothness, 0.0f, 1.0f));
    impl.composite.setUniform("uScanlines", std::clamp(settings.crt.scanlines, 0.0f, 1.0f));
    impl.composite.setUniform("uCurvature", std::clamp(settings.crt.curvature, 0.0f, 1.0f));
    impl.composite.setUniform("uOutputSrgb", settings.outputSrgb);
    impl.composite.setUniform("uResolution",
                              vec2(static_cast<f32>(width), static_cast<f32>(height)));
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ++stats.passes;
    ++stats.drawCalls;

    state.bindVertexArray(0);
    Shader::Unbind();
    if (bloom) {
        // Einheit 1 nicht mit einer Bloom-Textur zurücklassen.
        state.bindTexture(GL_TEXTURE_2D, 0, 1);
    }

    if (timed) {
        impl.timer.end();
    }
    f32 gpuMilliseconds = 0.0f;
    if (impl.timer.resolve(gpuMilliseconds)) {
        stats.gpuTimeMs = gpuMilliseconds;
    } else {
        stats.gpuTimeMs = impl.timer.getLastMilliseconds();
    }
    impl.stats = stats;
}

} // namespace sgl
