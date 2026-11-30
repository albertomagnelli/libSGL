#include <catch_amalgamated.hpp>

#include <array>
#include <memory>

#include <sgl/GL.hpp>
#include <sgl/GLState.hpp>
#include <sgl/GpuTimer.hpp>
#include <sgl/Image.hpp>
#include <sgl/Render2d.hpp>
#include <sgl/Texture.hpp>
#include <sgl/Window.hpp>

using namespace sgl;

namespace {

struct GlStubLog {
    int enable{0};
    int disable{0};
    int blendFunc{0};
    int depthFunc{0};
    int depthMask{0};
    int cullFace{0};
    int viewport{0};
    int useProgram{0};
    int bindVertexArray{0};
    int bindBuffer{0};
    int activeTexture{0};
    int bindTexture{0};
    int isEnabled{0};
};

GlStubLog g_stubLog{};

void GL_APIENTRY StubEnable(GLenum) {
    ++g_stubLog.enable;
}
void GL_APIENTRY StubDisable(GLenum) {
    ++g_stubLog.disable;
}
void GL_APIENTRY StubBlendFunc(GLenum, GLenum) {
    ++g_stubLog.blendFunc;
}
void GL_APIENTRY StubDepthFunc(GLenum) {
    ++g_stubLog.depthFunc;
}
void GL_APIENTRY StubDepthMask(GLboolean) {
    ++g_stubLog.depthMask;
}
void GL_APIENTRY StubCullFace(GLenum) {
    ++g_stubLog.cullFace;
}
void GL_APIENTRY StubViewport(GLint, GLint, GLsizei, GLsizei) {
    ++g_stubLog.viewport;
}
void GL_APIENTRY StubUseProgram(GLuint) {
    ++g_stubLog.useProgram;
}
void GL_APIENTRY StubBindVertexArray(GLuint) {
    ++g_stubLog.bindVertexArray;
}
void GL_APIENTRY StubBindBuffer(GLenum, GLuint) {
    ++g_stubLog.bindBuffer;
}
void GL_APIENTRY StubActiveTexture(GLenum) {
    ++g_stubLog.activeTexture;
}
void GL_APIENTRY StubBindTexture(GLenum, GLuint) {
    ++g_stubLog.bindTexture;
}
GLboolean GL_APIENTRY StubIsEnabled(GLenum) {
    ++g_stubLog.isEnabled;
    return GL_TRUE;
}

// Ersetzt die GL-Funktionszeiger fÃ¼r Tests ohne Kontext und stellt sie danach
// wieder her.
struct GlStateStubs {
    GlStateStubs() {
        g_stubLog = {};
        m_enable = gl::glEnable;
        m_disable = gl::glDisable;
        m_blendFunc = gl::glBlendFunc;
        m_depthFunc = gl::glDepthFunc;
        m_depthMask = gl::glDepthMask;
        m_cullFace = gl::glCullFace;
        m_viewport = gl::glViewport;
        m_useProgram = gl::glUseProgram;
        m_bindVertexArray = gl::glBindVertexArray;
        m_bindBuffer = gl::glBindBuffer;
        m_activeTexture = gl::glActiveTexture;
        m_bindTexture = gl::glBindTexture;
        m_isEnabled = gl::glIsEnabled;

        gl::glEnable = &StubEnable;
        gl::glDisable = &StubDisable;
        gl::glBlendFunc = &StubBlendFunc;
        gl::glDepthFunc = &StubDepthFunc;
        gl::glDepthMask = &StubDepthMask;
        gl::glCullFace = &StubCullFace;
        gl::glViewport = &StubViewport;
        gl::glUseProgram = &StubUseProgram;
        gl::glBindVertexArray = &StubBindVertexArray;
        gl::glBindBuffer = &StubBindBuffer;
        gl::glActiveTexture = &StubActiveTexture;
        gl::glBindTexture = &StubBindTexture;
        gl::glIsEnabled = &StubIsEnabled;

        GetGLState().invalidate();
        GetGLState().resetStats();
    }

    ~GlStateStubs() {
        gl::glEnable = m_enable;
        gl::glDisable = m_disable;
        gl::glBlendFunc = m_blendFunc;
        gl::glDepthFunc = m_depthFunc;
        gl::glDepthMask = m_depthMask;
        gl::glCullFace = m_cullFace;
        gl::glViewport = m_viewport;
        gl::glUseProgram = m_useProgram;
        gl::glBindVertexArray = m_bindVertexArray;
        gl::glBindBuffer = m_bindBuffer;
        gl::glActiveTexture = m_activeTexture;
        gl::glBindTexture = m_bindTexture;
        gl::glIsEnabled = m_isEnabled;
        GetGLState().invalidate();
    }

    decltype(gl::glEnable) m_enable{};
    decltype(gl::glDisable) m_disable{};
    decltype(gl::glBlendFunc) m_blendFunc{};
    decltype(gl::glDepthFunc) m_depthFunc{};
    decltype(gl::glDepthMask) m_depthMask{};
    decltype(gl::glCullFace) m_cullFace{};
    decltype(gl::glViewport) m_viewport{};
    decltype(gl::glUseProgram) m_useProgram{};
    decltype(gl::glBindVertexArray) m_bindVertexArray{};
    decltype(gl::glBindBuffer) m_bindBuffer{};
    decltype(gl::glActiveTexture) m_activeTexture{};
    decltype(gl::glBindTexture) m_bindTexture{};
    decltype(gl::glIsEnabled) m_isEnabled{};
};

// â”€â”€ GpuTimer-Stubs
// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

struct GpuTimerStubLog {
    int genQueries{0};
    int deleteQueries{0};
    int queryCounter{0};
    int availability{0};
    int result{0};
};

GpuTimerStubLog g_timerLog{};
GLuint64 g_nextQueryResult{1'000'000};

void GL_APIENTRY StubGenQueries(GLsizei count, GLuint* ids) {
    ++g_timerLog.genQueries;
    for (GLsizei i = 0; i < count; ++i) {
        ids[i] = 100u + static_cast<GLuint>(i);
    }
}
void GL_APIENTRY StubDeleteQueries(GLsizei, const GLuint*) {
    ++g_timerLog.deleteQueries;
}
void GL_APIENTRY StubQueryCounter(GLuint, GLenum) {
    ++g_timerLog.queryCounter;
}
void GL_APIENTRY StubGetQueryObjectuiv(GLuint, GLenum, GLuint* value) {
    ++g_timerLog.availability;
    *value = 1;
}
void GL_APIENTRY StubGetQueryObjectui64v(GLuint, GLenum, GLuint64* value) {
    ++g_timerLog.result;
    *value = g_nextQueryResult;
    g_nextQueryResult += 2'500'000;
}

struct GpuTimerStubs {
    GpuTimerStubs(const bool supported = true) {
        g_timerLog = {};
        g_nextQueryResult = 1'000'000;
        m_genQueries = gl::glGenQueries;
        m_deleteQueries = gl::glDeleteQueries;
        m_queryCounter = gl::glQueryCounter;
        m_getQueryObjectuiv = gl::glGetQueryObjectuiv;
        m_getQueryObjectui64v = gl::glGetQueryObjectui64v;

        gl::glGenQueries = supported ? &StubGenQueries : nullptr;
        gl::glDeleteQueries = &StubDeleteQueries;
        gl::glQueryCounter = &StubQueryCounter;
        gl::glGetQueryObjectuiv = &StubGetQueryObjectuiv;
        gl::glGetQueryObjectui64v = &StubGetQueryObjectui64v;
    }

    ~GpuTimerStubs() {
        gl::glGenQueries = m_genQueries;
        gl::glDeleteQueries = m_deleteQueries;
        gl::glQueryCounter = m_queryCounter;
        gl::glGetQueryObjectuiv = m_getQueryObjectuiv;
        gl::glGetQueryObjectui64v = m_getQueryObjectui64v;
    }

    decltype(gl::glGenQueries) m_genQueries{};
    decltype(gl::glDeleteQueries) m_deleteQueries{};
    decltype(gl::glQueryCounter) m_queryCounter{};
    decltype(gl::glGetQueryObjectuiv) m_getQueryObjectuiv{};
    decltype(gl::glGetQueryObjectui64v) m_getQueryObjectui64v{};
};

// â”€â”€ Echter GL-Kontext fÃ¼r Render2d-Stats
// â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€â”€

struct StatsTestContext {
    StatsTestContext() {
        if (auto result = Init(); !result)
            return;

        WindowHints hints;
        hints.width = 160;
        hints.height = 160;
        hints.title = "sgl stats test";
        hints.visible = false;
        hints.contextVersionMajor = 3;
        hints.contextVersionMinor = 3;
        hints.contextProfile = ContextProfile::Core;

        auto window = Window::Create(hints);
        if (!window) {
            Terminate();
            return;
        }
        this->window = std::move(*window);
        this->window->makeContextCurrent();
        gl::Load();
    }

    ~StatsTestContext() {
        window.reset();
        Terminate();
    }

    std::unique_ptr<Window> window;
};

} // namespace

TEST_CASE("GLState unterdrueckt redundante Zustandsaufrufe", "[glstate]") {
    GlStateStubs stubs;
    GLState& state = GetGLState();

    state.enable(GL_BLEND);
    state.enable(GL_BLEND);
    REQUIRE(g_stubLog.enable == 1);
    REQUIRE(state.getStats().redundantCalls == 1);
    REQUIRE(state.isEnabled(GL_BLEND));

    state.disable(GL_BLEND);
    state.disable(GL_BLEND);
    REQUIRE(g_stubLog.disable == 1);

    state.setBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    state.setBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    REQUIRE(g_stubLog.blendFunc == 1);

    state.setDepthFunc(GL_LEQUAL);
    state.setDepthFunc(GL_LEQUAL);
    REQUIRE(g_stubLog.depthFunc == 1);

    state.setDepthMask(false);
    state.setDepthMask(false);
    REQUIRE(g_stubLog.depthMask == 1);

    state.setCullFace(GL_BACK);
    state.setCullFace(GL_BACK);
    REQUIRE(g_stubLog.cullFace == 1);

    state.setViewport(0, 0, 128, 128);
    state.setViewport(0, 0, 128, 128);
    REQUIRE(g_stubLog.viewport == 1);

    state.useProgram(42);
    state.useProgram(42);
    REQUIRE(g_stubLog.useProgram == 1);
    REQUIRE(state.getProgram() == 42u);

    state.bindVertexArray(7);
    state.bindVertexArray(7);
    REQUIRE(g_stubLog.bindVertexArray == 1);

    state.setActiveTexture(0);
    state.setActiveTexture(0);
    REQUIRE(g_stubLog.activeTexture == 1);
}

TEST_CASE("GLState invalidate verwirft den Cache", "[glstate]") {
    GlStateStubs stubs;
    GLState& state = GetGLState();

    state.enable(GL_BLEND);
    state.enable(GL_BLEND);
    REQUIRE(g_stubLog.enable == 1);

    state.invalidate();
    state.enable(GL_BLEND);
    REQUIRE(g_stubLog.enable == 2);
    REQUIRE_FALSE(state.isProgramKnown());

    // Unbekannte Capabilities werden nie gecacht.
    state.enable(GL_RASTERIZER_DISCARD);
    state.enable(GL_RASTERIZER_DISCARD);
    REQUIRE(g_stubLog.enable == 4);
}

TEST_CASE("GLState queryCapability liest den Treiberzustand", "[glstate]") {
    GlStateStubs stubs;
    GLState& state = GetGLState();

    REQUIRE(state.queryCapability(GL_SCISSOR_TEST));
    REQUIRE(g_stubLog.isEnabled == 1);
    REQUIRE(state.isEnabled(GL_SCISSOR_TEST));

    state.invalidate();
    REQUIRE_FALSE(state.isEnabled(GL_SCISSOR_TEST));
}

TEST_CASE("GpuTimer liefert ein Ergebnis aus dem Query-Ring", "[glstate][gpstimer]") {
    GpuTimerStubs stubs;
    GpuTimer timer;

    REQUIRE(timer.begin());
    REQUIRE(timer.isActive());
    timer.end();
    REQUIRE_FALSE(timer.isActive());

    f32 milliseconds = 0.0f;
    REQUIRE(timer.resolve(milliseconds));
    REQUIRE(milliseconds == Catch::Approx(2.5f));
    REQUIRE(timer.getLastMilliseconds() == Catch::Approx(2.5f));
    REQUIRE(g_timerLog.queryCounter == 2);
    REQUIRE(g_timerLog.genQueries == 1);
}

TEST_CASE("GpuTimer ohne Query-Unterstuetzung ist ein No-Op", "[glstate][gpstimer]") {
    GpuTimerStubs stubs(false);
    GpuTimer timer;

    REQUIRE_FALSE(timer.begin());
    REQUIRE_FALSE(timer.isSupported());
    f32 milliseconds = 0.0f;
    REQUIRE_FALSE(timer.resolve(milliseconds));
}

TEST_CASE("Render2d meldet Draw-Calls und Texturwechsel", "[glstate][renderstats]") {
    StatsTestContext context;
    if (!context.window) {
        SKIP("Kein OpenGL-Kontext verfÃ¼gbar.");
    }

    Image red(4, 4, ImageFormat::Rgba);
    red.fill(std::array<u8, 4>{255, 0, 0, 255});
    Image blue(4, 4, ImageFormat::Rgba);
    blue.fill(std::array<u8, 4>{0, 0, 255, 255});
    const Texture2d redTexture = Texture2d::FromImage(red);
    const Texture2d blueTexture = Texture2d::FromImage(blue);

    gl::glViewport(0, 0, 160, 160);
    GetGLState().invalidate();
    GetGLState().resetStats();

    Batch2d batch;
    BeginBatch2d(&batch);
    DrawTexture(redTexture, Rectangle{0.0f, 0.0f, 64.0f, 64.0f},
                Rectangle{0.0f, 0.0f, 64.0f, 64.0f}, vec2(0.0f), 0.0f, WHITE);
    DrawTexture(blueTexture, Rectangle{0.0f, 0.0f, 64.0f, 64.0f},
                Rectangle{64.0f, 0.0f, 64.0f, 64.0f}, vec2(0.0f), 0.0f, WHITE);
    EndBatch2d();

    Render2d renderer(&batch);
    renderer.begin();
    renderer.end();

    const Render2dStats& stats = renderer.getStats();
    REQUIRE(stats.commands == 2);
    REQUIRE(stats.batches == 2);
    REQUIRE(stats.drawCalls == 2);
    REQUIRE(stats.textureSwitches == 2);
    REQUIRE(stats.vertices == 8);
    REQUIRE(stats.indices == 12);
    REQUIRE(stats.triangles == 4);
    REQUIRE(stats.stateChanges > 0);
    REQUIRE(stats.gpuTimeMs >= 0.0f);
}

TEST_CASE("PipelineState setzt Zustaende ohne Redundanz", "[glstate][pipeline]") {
    GlStateStubs stubs;
    GLState& state = GetGLState();
    state.resetStats();

    PipelineState pipeline;
    pipeline.depthTest = true;
    pipeline.depthWrite = true;
    pipeline.depthFunc = GL_LEQUAL;
    pipeline.blend = true;
    pipeline.blendSource = GL_SRC_ALPHA;
    pipeline.blendDestination = GL_ONE_MINUS_SRC_ALPHA;
    pipeline.cullFace = false;

    state.applyPipeline(pipeline);
    const u32 firstChanges = state.getStats().stateChanges;
    REQUIRE(firstChanges > 0);

    state.applyPipeline(pipeline);
    REQUIRE(state.getStats().stateChanges == firstChanges);
    REQUIRE(state.getStats().redundantCalls > 0);
}
