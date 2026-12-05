#include <sgl/Render2d.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include <mapbox/earcut.hpp>

#include <sgl/Context.hpp>
#include <sgl/Font.hpp>
#include <sgl/GL.hpp>
#include <sgl/GLState.hpp>
#include <sgl/GpuTimer.hpp>
#include <sgl/Log.hpp>
#include <sgl/MeshVertex.hpp>
#include <sgl/Model.hpp>
#include <sgl/Shader.hpp>
#include <sgl/Sprite.hpp>
#include <sgl/Texture.hpp>
#include <sgl/Window.hpp>

#include "gl/GlBuffer.hpp"
#include "gl/StrokeTessellate.hpp"

namespace sgl {

using namespace gl;

namespace detail {

struct Batch2dAccess {
    static std::size_t VertexCount(const Batch2d& batch) { return batch.m_vertices.size(); }
    static std::size_t IndexCount(const Batch2d& batch) { return batch.m_indices.size(); }
    static std::size_t CommandCount(const Batch2d& batch) { return batch.m_commands.size(); }

    static const void* VertexData(const Batch2d& batch) { return batch.m_vertices.data(); }
    static const void* IndexData(const Batch2d& batch) { return batch.m_indices.data(); }
    static std::size_t VertexStride() { return sizeof(Batch2d::Vertex); }

    static std::size_t OffsetPosition() { return offsetof(Batch2d::Vertex, position); }
    static std::size_t OffsetLocal() { return offsetof(Batch2d::Vertex, local); }
    static std::size_t OffsetUv() { return offsetof(Batch2d::Vertex, uv); }
    static std::size_t OffsetDepth() { return offsetof(Batch2d::Vertex, depth); }
    static std::size_t OffsetColor() { return offsetof(Batch2d::Vertex, color); }
    static std::size_t OffsetMode() { return offsetof(Batch2d::Vertex, mode); }

    static void AddVertex(Batch2d& batch, const vec2 position, const vec2 local,
                          const vec2 uv, const vec4 color, const f32 mode) {
        batch.m_vertices.push_back(Batch2d::Vertex{position, local, uv, 0.0f, color, mode});
    }

    static void AddIndex(Batch2d& batch, const u32 index) { batch.m_indices.push_back(index); }

    static void AddCommand(Batch2d& batch, const bool lines, const u32 firstVertex,
                           const u32 vertexCount, const u32 firstIndex, const u32 indexCount,
                           const Font* font = nullptr,
                           const Texture2d* texture = nullptr,
                           const bool linePath = false) {
        if (indexCount == 0) return;

        const Render2dCommandKind kind =
            (font != nullptr)      ? Render2dCommandKind::Text
            : (texture != nullptr) ? Render2dCommandKind::Textured
            : (lines || linePath)  ? Render2dCommandKind::Line
                                   : Render2dCommandKind::Shape;

        batch.m_commands.push_back(Batch2d::Command{firstVertex, vertexCount, firstIndex,
                                                    indexCount, lines, font, texture, kind});
        ++batch.m_revision;
    }

    static Render2dCommandKind CommandKind(const Batch2d& batch, const std::size_t command) {
        return batch.m_commands[command].kind;
    }

    static void SetDepth(Batch2d& batch, const std::size_t vertex, const f32 depth) {
        batch.m_vertices[vertex].depth = depth;
        ++batch.m_revision;
    }

    static u64 Revision(const Batch2d& batch) { return batch.m_revision; }

    // Fingerabdruck der Batch-Geometrie. Er entscheidet, ob die GPU-Puffer eines
    // Batches unveraendert bleiben. Die Kommando-Felder werden einzeln gemischt,
    // weil das Command-Struct Filling-Bytes enthaelt.
    static u64 ContentHash(const Batch2d& batch) {
        const auto mix = [](u64 state, u64 value) {
            state ^= value + 0x9e3779b97f4a7c15ull + (state << 6u) + (state >> 2u);
            return state;
        };

        u64 state = 0xcbf29ce484222325ull;
        state = mix(state, static_cast<u64>(batch.m_vertices.size()));
        state = mix(state, static_cast<u64>(batch.m_indices.size()));
        state = mix(state, static_cast<u64>(batch.m_commands.size()));

        // Die Vertex-Felder werden einzeln gemischt: das Struct enthaelt
        // Filling-Bytes, deren Inhalt nicht definiert ist.
        const auto bits = [](const f32 value) {
            return static_cast<u64>(std::bit_cast<u32>(value));
        };

        for (const Batch2d::Vertex& vertex : batch.m_vertices) {
            state = mix(state, bits(vertex.position.x));
            state = mix(state, bits(vertex.position.y));
            state = mix(state, bits(vertex.local.x));
            state = mix(state, bits(vertex.local.y));
            state = mix(state, bits(vertex.uv.x));
            state = mix(state, bits(vertex.uv.y));
            state = mix(state, bits(vertex.depth));
            state = mix(state, bits(vertex.color.x));
            state = mix(state, bits(vertex.color.y));
            state = mix(state, bits(vertex.color.z));
            state = mix(state, bits(vertex.color.w));
            state = mix(state, bits(vertex.mode));
        }

        for (std::size_t i = 0; i < batch.m_indices.size(); i += 8u) {
            u64 value = 0u;
            for (std::size_t k = 0; k < 8u && i + k < batch.m_indices.size(); ++k) {
                value |= static_cast<u64>(batch.m_indices[i + k]) << (k * 4u);
            }
            state = mix(state, value);
        }

        for (const Batch2d::Command& command : batch.m_commands) {
            state = mix(state, static_cast<u64>(command.firstVertex));
            state = mix(state, static_cast<u64>(command.vertexCount));
            state = mix(state, static_cast<u64>(command.firstIndex));
            state = mix(state, static_cast<u64>(command.indexCount));
            state = mix(state, static_cast<u64>(command.lines ? 1u : 0u));
            state = mix(state, reinterpret_cast<u64>(command.font));
            state = mix(state, reinterpret_cast<u64>(command.texture));
        }
        return state;
    }

    static std::size_t CommandFirstVertex(const Batch2d& batch, const std::size_t command) {
        return batch.m_commands[command].firstVertex;
    }

    static std::size_t CommandVertexCount(const Batch2d& batch, const std::size_t command) {
        return batch.m_commands[command].vertexCount;
    }

    static std::size_t CommandFirstIndex(const Batch2d& batch, const std::size_t command) {
        return batch.m_commands[command].firstIndex;
    }

    static std::size_t CommandIndexCount(const Batch2d& batch, const std::size_t command) {
        return batch.m_commands[command].indexCount;
    }

    static bool CommandLines(const Batch2d& batch, const std::size_t command) {
        return batch.m_commands[command].lines;
    }

    static const Font* CommandFont(const Batch2d& batch, const std::size_t command) {
        return batch.m_commands[command].font;
    }

    static const Texture2d* CommandTexture(const Batch2d& batch, const std::size_t command) {
        return batch.m_commands[command].texture;
    }

    static void SetCollecting(Batch2d& batch, const bool collecting) {
        batch.m_collecting = collecting;
    }

    static bool IsCollecting(const Batch2d& batch) { return batch.m_collecting; }
};

}  // namespace detail

namespace {

constexpr f32 kPi = 3.14159265358979323846f;
constexpr f32 kDegreesToRadians = kPi / 180.0f;
constexpr f32 kEpsilon = 1e-6f;
// Hoechster Oeffnungswinkel eines Segments eines Round-Joins oder Round-Caps.
constexpr f32 kRoundJoinStep = 0.2617993877991494f;  // 15 Grad

Batch2d* g_collectingBatch = nullptr;
bool     g_warnedNoCollection = false;
bool     g_textPixelSnap = false;

// Sammelpuffer der Linien-Tessellation: die 2D-Sammlung laeuft pro Thread ueber
// einen aktiven Batch, deshalb reicht ein Sammelpuffer fuer die dicke Linie.
detail::StrokeGeometry g_strokeGeometry;

Batch2d& ActiveBatch() { return *g_collectingBatch; }

std::size_t VertexCount() { return detail::Batch2dAccess::VertexCount(ActiveBatch()); }
std::size_t IndexCount() { return detail::Batch2dAccess::IndexCount(ActiveBatch()); }

u32 AddVertex(const vec2 position, const vec2 local, const Color color, const f32 mode,
              const vec2 uv = vec2(0.0f)) {
    Batch2d& batch = ActiveBatch();
    const u32 index = static_cast<u32>(detail::Batch2dAccess::VertexCount(batch));

    detail::Batch2dAccess::AddVertex(batch, position, local, uv, color.toVec4(), mode);
    return index;
}

void AddIndex(const u32 index) { detail::Batch2dAccess::AddIndex(ActiveBatch(), index); }

void AddCommand(const bool lines, const u32 firstVertex, const u32 vertexCount,
                const u32 firstIndex, const u32 indexCount, const Font* font = nullptr,
                const Texture2d* texture = nullptr, const bool linePath = false) {
    detail::Batch2dAccess::AddCommand(ActiveBatch(), lines, firstVertex, vertexCount, firstIndex,
                                      indexCount, font, texture, linePath);
}

void WarnNoCollection() {
    if (g_warnedNoCollection) return;

    SLOGW << "Render2d: Draw ohne aktiven Batch2d (BeginBatch2d fehlt)";
    g_warnedNoCollection = true;
}

template <typename Function>
void Collect(Function&& function) {
    if (g_collectingBatch == nullptr) {
        WarnNoCollection();
        return;
    }

    function();
}

struct FontTexture {
    Texture2d   texture;
    const Image* atlas{nullptr};
    const u8*    data{nullptr};
    i32          width{0};
    i32          height{0};
    FontKind     kind{FontKind::Bitmap};
};

struct Render2dDevice {
    u64    contextId{0};
    Shader shader;

    // GPU-Geometrie pro Batch. Ein Batch mit unveraenderter Revision bleibt auf der
    // GPU liegen; nur geaenderte Batches werden neu hochgeladen.
    struct GeometryCache {
        const Batch2d* batch{nullptr};
        u64          revision{0};
        u64          contentHash{0};
        std::size_t  vertexCount{0};
        std::size_t  indexCount{0};
        std::size_t  vertexCapacity{0};
        std::size_t  indexCapacity{0};
        u32          vao{0};
        u32          vbo{0};
        u32          ebo{0};
        u64          lastUse{0};
    };

    std::vector<GeometryCache> geometryCache;
    u64 geometryFrame{0};
    u64 geometryUploads{0};
    u64 geometryCacheHits{0};

    std::unordered_map<const Font*, FontTexture> fontTextures;

    // Query-Ids gelten pro Kontext: ein Timer darf nicht ueber die Lebenszeit eines
    // OpenGL-Kontexts hinaus verwendet werden, sonst bedient sich der naechste
    // Kontext an fremden, laengst ungueltigen Query-Namen.
    GpuTimer frameTimer;
};

// Shader und Puffer gelten pro OpenGL-Kontext; bewusst nicht freigegeben, weil
// GL-Objekte nicht nach der Kontextzerstoerung geloescht werden duerfen.
std::vector<std::unique_ptr<Render2dDevice>>& Devices() {
    static auto* devices = new std::vector<std::unique_ptr<Render2dDevice>>();
    return *devices;
}

constexpr auto Render2dVertexShader = R"(
layout(location = 0) in vec2  aPosition;
layout(location = 1) in vec2  aLocal;
layout(location = 2) in vec2  aUv;
layout(location = 3) in float aDepth;
layout(location = 4) in vec4  aColor;
layout(location = 5) in float aMode;

uniform vec2 uViewport;
uniform mat3 uTransform;

out vec2  vLocal;
out vec2  vUv;
out vec4  vColor;
out float vMode;

void main() {
    vLocal = aLocal;
    vUv    = aUv;
    vColor = aColor;
    vMode  = aMode;

    const vec3 transformed = uTransform * vec3(aPosition, 1.0);

    gl_Position = vec4(((transformed.x / uViewport.x) * 2.0) - 1.0,
                       1.0 - ((transformed.y / uViewport.y) * 2.0),
                       (aDepth * 2.0) - 1.0,
                       1.0);
}
)";

constexpr auto Render2dFragmentShader = R"(
in vec2  vLocal;
in vec2  vUv;
in vec4  vColor;
in float vMode;

uniform sampler2D uTexture;

out vec4 fragColor;

void main() {
    if (vMode > 4.5) {
        // Dicke 2D-Linie: local.x ist die Querkoordinate (-1 Innenkante, +1
        // Aussenkante). Die Ableitung liefert eine bildschirmabhaengige
        // Weichzeichnung der Laengskanten, ohne MSAA.
        const float edge = abs(vLocal.x);
        const float feather = max(fwidth(edge) * 0.5, 0.001);
        const float alpha = 1.0 - smoothstep(1.0 - feather, 1.0, edge);
        if (alpha <= 0.0) discard;

        fragColor = vec4(vColor.rgb, vColor.a * alpha);
        return;
    }

    if (vMode > 3.5) {
        const vec4 texel = texture(uTexture, vUv);
        if (texel.a <= 0.0) discard;

        fragColor = texel * vColor;
        return;
    }

    if (vMode > 3.1) {
        const vec3  msd = texture(uTexture, vUv).rgb;
        const float distance = max(min(msd.r, msd.g), min(max(msd.r, msd.g), msd.b));
        const float smoothing = max(fwidth(distance) * 0.5, 0.001);
        const float alpha = smoothstep(0.5 - smoothing, 0.5 + smoothing, distance);
        if (alpha <= 0.0) discard;

        fragColor = vec4(vColor.rgb, vColor.a * alpha);
        return;
    }

    if (vMode > 2.5) {
        const float distance = texture(uTexture, vUv).r;
        const float smoothing = max(fwidth(distance) * 0.5, 0.001);
        const float alpha = smoothstep(0.5 - smoothing, 0.5 + smoothing, distance);
        if (alpha <= 0.0) discard;

        fragColor = vec4(vColor.rgb, vColor.a * alpha);
        return;
    }

    if (vMode > 1.5) {
        const float alpha = texture(uTexture, vUv).a;
        if (alpha <= 0.0) discard;

        fragColor = vec4(vColor.rgb, vColor.a * alpha);
        return;
    }

    if (vMode > 0.5) {
        const float distance = length(vLocal);
        if (distance > 1.0) discard;

        const float feather = max(fwidth(distance) * 1.5, 0.001);
        const float alpha = 1.0 - smoothstep(1.0 - feather, 1.0, distance);

        fragColor = vec4(vColor.rgb, vColor.a * alpha);
        return;
    }

    fragColor = vColor;
}
)";

Render2dDevice* DeviceForCurrentContext() {
    Window* current = GetCurrentWindow();

    if ((current == nullptr) || (glCreateVertexArrays == nullptr)) {
        SLOGE << "Render2d: kein aktiver OpenGL-Kontext (Window noetig)";
        return nullptr;
    }

    const u64 contextId = current->getWindowId();

    for (const std::unique_ptr<Render2dDevice>& device : Devices()) {
        if (device->contextId == contextId) return device.get();
    }

    auto device = std::make_unique<Render2dDevice>();
    device->contextId = contextId;

    std::vector<StageSource> stages;
    StageSource vertex;
    vertex.stage = ShaderStage::Vertex;
    vertex.source = Render2dVertexShader;
    vertex.debugName = "render2d vertex";
    StageSource fragment;
    fragment.stage = ShaderStage::Fragment;
    fragment.source = Render2dFragmentShader;
    fragment.debugName = "render2d fragment";
    stages.push_back(std::move(vertex));
    stages.push_back(std::move(fragment));

    device->shader = Shader::FromSources(std::move(stages));
    if (!device->shader.isValid()) {
        SLOGE << "Render2d: Shader laesst sich nicht bauen: " << device->shader.getLastError();
        return nullptr;
    }

    Devices().push_back(std::move(device));
    return Devices().back().get();
}

u32 Create2dVertexArray() {
    u32 vertexArray = 0;
    glCreateVertexArrays(1, &vertexArray);

    const auto setAttrib = [vertexArray](const GLuint index, const GLint components,
                                         const std::size_t offset) {
        glEnableVertexArrayAttrib(vertexArray, index);
        glVertexArrayAttribFormat(vertexArray, index, components, GL_FLOAT, GL_FALSE,
                                  static_cast<GLuint>(offset));
        glVertexArrayAttribBinding(vertexArray, index, 0);
    };

    setAttrib(0, 2, detail::Batch2dAccess::OffsetPosition());
    setAttrib(1, 2, detail::Batch2dAccess::OffsetLocal());
    setAttrib(2, 2, detail::Batch2dAccess::OffsetUv());
    setAttrib(3, 1, detail::Batch2dAccess::OffsetDepth());
    setAttrib(4, 4, detail::Batch2dAccess::OffsetColor());
    setAttrib(5, 1, detail::Batch2dAccess::OffsetMode());

    return vertexArray;
}

// Hoechstens so viele Batches halten eigene GPU-Puffer; der am laengsten nicht
// benutzte Eintrag wird wiederverwendet.
constexpr std::size_t kMaxBatch2dGeometryEntries = 8;

Render2dDevice::GeometryCache& AcquireGeometryCache(Render2dDevice& device, const Batch2d& batch) {
    for (auto& entry : device.geometryCache) {
        if (entry.batch == &batch) return entry;
    }

    if (device.geometryCache.size() < kMaxBatch2dGeometryEntries) {
        Render2dDevice::GeometryCache entry;
        entry.batch = &batch;
        entry.vao = Create2dVertexArray();
        glCreateBuffers(1, &entry.vbo);
        glCreateBuffers(1, &entry.ebo);
        device.geometryCache.push_back(entry);
        return device.geometryCache.back();
    }

    auto victim = device.geometryCache.begin();
    for (auto candidate = device.geometryCache.begin(); candidate != device.geometryCache.end();
         ++candidate) {
        if (candidate->lastUse < victim->lastUse) victim = candidate;
    }

    // Der Eintrag wird ueberschrieben; Puffer und VAO bleiben erhalten.
    victim->batch = &batch;
    victim->revision = 0u;
    victim->contentHash = 0u;
    victim->vertexCount = 0u;
    victim->indexCount = 0u;
    return *victim;
}

void AddQuad(const vec2 a, const vec2 b, const vec2 c, const vec2 d, const Color color) {
    const u32 baseVertex = static_cast<u32>(VertexCount());
    const u32 baseIndex  = static_cast<u32>(IndexCount());

    AddVertex(a, vec2(0.0f), color, 0.0f);
    AddVertex(b, vec2(0.0f), color, 0.0f);
    AddVertex(c, vec2(0.0f), color, 0.0f);
    AddVertex(d, vec2(0.0f), color, 0.0f);

    AddIndex(baseVertex + 0);
    AddIndex(baseVertex + 1);
    AddIndex(baseVertex + 2);
    AddIndex(baseVertex + 0);
    AddIndex(baseVertex + 2);
    AddIndex(baseVertex + 3);

    AddCommand(false, baseVertex, 4, baseIndex, 6);
}

void AddTriangleGeometry(const vec2 a, const vec2 b, const vec2 c, const Color color) {
    const vec2 ab = b - a;
    const vec2 ac = c - a;
    if (const f32 area = (ab.x * ac.y) - (ab.y * ac.x); std::abs(area) <= kEpsilon) return;

    const u32 baseVertex = static_cast<u32>(VertexCount());
    const u32 baseIndex  = static_cast<u32>(IndexCount());

    AddVertex(a, vec2(0.0f), color, 0.0f);
    AddVertex(b, vec2(0.0f), color, 0.0f);
    AddVertex(c, vec2(0.0f), color, 0.0f);

    AddIndex(baseVertex + 0);
    AddIndex(baseVertex + 1);
    AddIndex(baseVertex + 2);

    AddCommand(false, baseVertex, 3, baseIndex, 3);
}

i32 EllipseSegments(const f32 radiusX, const f32 radiusY) {
    const f32 radius = std::max(radiusX, radiusY);
    return std::clamp(static_cast<i32>(std::ceil(radius * 0.75f)), 24, 128);
}

std::vector<vec2> EllipsePoints(const vec2 center, const f32 radiusX, const f32 radiusY,
                                const f32 rotationDegrees, const i32 segments) {
    std::vector<vec2> points;
    points.reserve(static_cast<std::size_t>(segments));

    const f32 rotation = rotationDegrees * kDegreesToRadians;
    const f32 cosR     = std::cos(rotation);
    const f32 sinR     = std::sin(rotation);

    for (i32 i = 0; i < segments; ++i) {
        const f32 angle = (2.0f * kPi * static_cast<f32>(i)) / static_cast<f32>(segments);
        const vec2 unit(std::cos(angle), std::sin(angle));
        const vec2 scaled(unit.x * radiusX, unit.y * radiusY);
        const vec2 rotated((scaled.x * cosR) - (scaled.y * sinR),
                           (scaled.x * sinR) + (scaled.y * cosR));
        points.push_back(center + rotated);
    }

    return points;
}

void AddEllipseFill(const vec2 center, const f32 radiusX, const f32 radiusY,
                    const f32 rotationDegrees, const Color color) {
    if ((radiusX <= 0.0f) || (radiusY <= 0.0f)) return;

    const i32 segments = EllipseSegments(radiusX, radiusY);
    const std::vector<vec2> points =
        EllipsePoints(center, radiusX, radiusY, rotationDegrees, segments);

    const u32 baseVertex = static_cast<u32>(VertexCount());
    const u32 baseIndex  = static_cast<u32>(IndexCount());

    AddVertex(center, vec2(0.0f), color, 1.0f);

    const f32 rotation = rotationDegrees * kDegreesToRadians;
    const f32 cosR     = std::cos(rotation);
    const f32 sinR     = std::sin(rotation);

    for (const vec2& point : points) {
        const vec2 offset(point.x - center.x, point.y - center.y);
        const vec2 unrotated((offset.x * cosR) + (offset.y * sinR),
                             (-offset.x * sinR) + (offset.y * cosR));
        const vec2 local(unrotated.x / radiusX, unrotated.y / radiusY);
        AddVertex(point, local, color, 1.0f);
    }

    for (i32 i = 0; i < segments; ++i) {
        AddIndex(baseVertex);
        AddIndex(baseVertex + 1 + static_cast<u32>(i));
        AddIndex(baseVertex + 1 + static_cast<u32>((i + 1) % segments));
    }

    AddCommand(false, baseVertex, static_cast<u32>(segments + 1), baseIndex,
               static_cast<u32>(segments * 3));
}

void AddPolygonFill(const std::span<const vec2> outline,
                    const std::span<const std::span<const vec2>> holes, const Color color) {
    if (outline.size() < 3) return;

    std::vector<std::vector<std::array<f64, 2>>> rings;
    rings.reserve(1 + holes.size());

    auto addRing = [&rings](const std::span<const vec2> ring) {
        if (ring.size() < 3) return;

        std::vector<std::array<f64, 2>> points;
        points.reserve(ring.size());
        for (const vec2& point : ring) {
            points.push_back({static_cast<f64>(point.x), static_cast<f64>(point.y)});
        }
        rings.push_back(std::move(points));
    };

    addRing(outline);
    for (const std::span<const vec2> hole : holes) addRing(hole);

    const std::vector<u32> triangles = mapbox::earcut<u32>(rings);
    if (triangles.empty()) return;

    const u32 baseVertex = static_cast<u32>(VertexCount());
    const u32 baseIndex  = static_cast<u32>(IndexCount());

    u32 vertexCount = 0;
    for (const auto& ring : rings) {
        for (const auto& point : ring) {
            AddVertex(vec2(static_cast<f32>(point[0]), static_cast<f32>(point[1])), vec2(0.0f),
                      color, 0.0f);
            ++vertexCount;
        }
    }

    for (const u32 index : triangles) AddIndex(baseVertex + index);

    AddCommand(false, baseVertex, vertexCount, baseIndex, static_cast<u32>(triangles.size()));
}

// ─── Dicke Linien: Segmente, Joins, Caps, Strichmuster ──────────────────────

// Breite einer Linie als LineStyle: die Draw-Funktionen der Basis-API nehmen eine
// Breite entgegen, der Stil kommt aus dem Standardwert dazu.
LineStyle ThicknessStyle(const f32 thickness) {
    LineStyle style;
    style.width = thickness;
    return style;
}

// Ein dicker Linienzug als ein Kommando: duenne Linien bleiben GL_LINES, dicke
// werden als Maschen expandiert. Die Tessellation ist dieselbe wie die der
// statischen Linien-Meshes in ShapeMeshes.
void AddThickStroke(const std::span<const vec2> points, const bool closed, const LineStyle& style,
                    const Color color) {
    const u32 baseVertex = static_cast<u32>(VertexCount());
    const u32 baseIndex  = static_cast<u32>(IndexCount());

    g_strokeGeometry.clear();
    detail::TessellateStroke(points, closed, style, g_strokeGeometry);

    const f32 mode = style.antialias ? 5.0f : 0.0f;
    for (std::size_t i = 0; i < g_strokeGeometry.positions.size(); ++i) {
        AddVertex(g_strokeGeometry.positions[i], g_strokeGeometry.local[i], color, mode);
    }
    for (const u32 index : g_strokeGeometry.indices) {
        AddIndex(baseVertex + index);
    }

    if (VertexCount() == baseVertex) return;

    AddCommand(false, baseVertex, static_cast<u32>(VertexCount()) - baseVertex, baseIndex,
               static_cast<u32>(IndexCount()) - baseIndex, nullptr, nullptr, true);
}

void AddLineLoop(const std::span<const vec2> points, const bool closed, const LineStyle& style,
                 const Color color) {
    if (points.size() < 2) return;

    if (detail::IsThinStroke(style)) {
        const u32 baseVertex = static_cast<u32>(VertexCount());
        const u32 baseIndex  = static_cast<u32>(IndexCount());

        const std::size_t segmentCount = closed ? points.size() : points.size() - 1;

        for (const vec2& point : points) {
            AddVertex(point, vec2(0.0f), color, 0.0f);
        }

        for (std::size_t i = 0; i < segmentCount; ++i) {
            AddIndex(baseVertex + static_cast<u32>(i));
            AddIndex(baseVertex + static_cast<u32>((i + 1) % points.size()));
        }

        AddCommand(true, baseVertex, static_cast<u32>(points.size()), baseIndex,
                   static_cast<u32>(segmentCount * 2));
        return;
    }

    AddThickStroke(points, closed, detail::WithWidth(style, style.width), color);
}

void AddLine(const vec2 from, const vec2 to, const LineStyle& style, const Color color) {
    const vec2 delta = to - from;
    if ((delta.x * delta.x) + (delta.y * delta.y) <= kEpsilon) return;

    if (detail::IsThinStroke(style)) {
        const u32 baseVertex = static_cast<u32>(VertexCount());
        const u32 baseIndex  = static_cast<u32>(IndexCount());

        AddVertex(from, vec2(0.0f), color, 0.0f);
        AddVertex(to, vec2(0.0f), color, 0.0f);

        AddIndex(baseVertex + 0);
        AddIndex(baseVertex + 1);

        AddCommand(true, baseVertex, 2, baseIndex, 2);
        return;
    }

    const std::array<vec2, 2> points{from, to};
    AddThickStroke(std::span<const vec2>(points), false, detail::WithWidth(style, style.width),
                   color);
}

void AddPolyline(const std::span<const vec2> points, const LineStyle& style, const Color color) {
    if (points.size() < 2) return;

    if (detail::IsThinStroke(style)) {
        const u32 baseVertex = static_cast<u32>(VertexCount());
        const u32 baseIndex  = static_cast<u32>(IndexCount());

        for (const vec2& point : points) {
            AddVertex(point, vec2(0.0f), color, 0.0f);
        }

        for (std::size_t i = 0; i + 1 < points.size(); ++i) {
            AddIndex(baseVertex + static_cast<u32>(i));
            AddIndex(baseVertex + static_cast<u32>(i + 1));
        }

        AddCommand(true, baseVertex, static_cast<u32>(points.size()), baseIndex,
                   static_cast<u32>((points.size() - 1) * 2));
        return;
    }

    AddThickStroke(points, false, detail::WithWidth(style, style.width), color);
}

vec2 CubicBezierPoint(const vec2 p0, const vec2 p1, const vec2 p2, const vec2 p3,
                      const f32 t) {
    const f32 u  = 1.0f - t;
    const f32 uu = u * u;
    const f32 tt = t * t;

    return (p0 * (uu * u)) + (p1 * (3.0f * uu * t)) + (p2 * (3.0f * u * tt)) +
           (p3 * (tt * t));
}

i32 SplineSegmentCount(const i32 requested) {
    return std::clamp(requested > 0 ? requested : 32, 2, 256);
}

void AppendCubicSamples(std::vector<vec2>& samples, const vec2 p0, const vec2 p1,
                        const vec2 p2, const vec2 p3, const i32 segments) {
    for (i32 i = 0; i < segments; ++i) {
        const f32 t = static_cast<f32>(i) / static_cast<f32>(segments);
        samples.push_back(CubicBezierPoint(p0, p1, p2, p3, t));
    }
}

void AddBezierSpline(const std::span<const vec2> points, const LineStyle& style, const Color color,
                     const i32 segmentsPerCurve) {
    if ((points.size() < 4) || ((points.size() - 1) % 3 != 0)) {
        // Nur einmal loggen, damit ein ungueltiger Draw-Aufruf in einer
        // Render-Schleife die Konsole nicht flutet.
        static bool reported = false;
        if (!reported) {
            SLOGE << "DrawBezierSpline: ungueltige Punktzahl " << points.size()
                  << " - erwartet 1 + 3n (Start, K1, K2, Ende, ...)";
            reported = true;
        }
        return;
    }

    const i32 segments = SplineSegmentCount(segmentsPerCurve);
    const std::size_t curveCount = (points.size() - 1) / 3;

    std::vector<vec2> samples;
    samples.reserve((curveCount * static_cast<std::size_t>(segments)) + 1);

    for (std::size_t i = 0; i + 3 < points.size(); i += 3) {
        AppendCubicSamples(samples, points[i], points[i + 1], points[i + 2], points[i + 3],
                           segments);
    }
    samples.push_back(points.back());

    AddPolyline(std::span<const vec2>(samples), style, color);
}

void AddCatmullRomSpline(const std::span<const vec2> points, const LineStyle& style,
                         const Color color, const i32 segmentsPerCurve) {
    if (points.size() < 2) return;

    if (points.size() == 2) {
        AddLine(points[0], points[1], style, color);
        return;
    }

    const i32         segments = SplineSegmentCount(segmentsPerCurve);
    const std::size_t count    = points.size();

    std::vector<vec2> samples;
    samples.reserve(((count - 1) * static_cast<std::size_t>(segments)) + 1);

    for (std::size_t i = 0; i + 1 < count; ++i) {
        // Gespiegelte Geisterpunkte an den Enden halten die Tangente stetig.
        const vec2 p0 = (i > 0) ? points[i - 1] : ((points[0] * 2.0f) - points[1]);
        const vec2 p1 = points[i];
        const vec2 p2 = points[i + 1];
        const vec2 p3 =
            (i + 2 < count) ? points[i + 2] : ((points[count - 1] * 2.0f) - points[count - 2]);

        const vec2 control1 = p1 + ((p2 - p0) / 6.0f);
        const vec2 control2 = p2 - ((p3 - p1) / 6.0f);

        AppendCubicSamples(samples, p1, control1, control2, p2, segments);
    }
    samples.push_back(points.back());

    AddPolyline(std::span<const vec2>(samples), style, color);
}

void AddRectangle(const Rectangle rectangle, const Color color) {
    if ((rectangle.width <= 0.0f) || (rectangle.height <= 0.0f)) return;

    const vec2 topLeft(rectangle.x, rectangle.y);
    const vec2 topRight(rectangle.x + rectangle.width, rectangle.y);
    const vec2 bottomRight(rectangle.x + rectangle.width, rectangle.y + rectangle.height);
    const vec2 bottomLeft(rectangle.x, rectangle.y + rectangle.height);

    AddQuad(topLeft, topRight, bottomRight, bottomLeft, color);
}

std::vector<vec2> RoundedRectanglePoints(const Rectangle rectangle, const f32 roundness,
                                        const i32 segments) {
    if ((rectangle.width <= 0.0f) || (rectangle.height <= 0.0f)) return {};

    const f32 radius = std::clamp(roundness, 0.0f, 1.0f) *
                       0.5f * std::min(rectangle.width, rectangle.height);

    if (radius <= kEpsilon) {
        return {
            vec2(rectangle.x, rectangle.y),
            vec2(rectangle.x + rectangle.width, rectangle.y),
            vec2(rectangle.x + rectangle.width, rectangle.y + rectangle.height),
            vec2(rectangle.x, rectangle.y + rectangle.height),
        };
    }

    const i32 count = std::clamp(segments, 1, 64);
    const f32 left = rectangle.x;
    const f32 top = rectangle.y;
    const f32 right = rectangle.x + rectangle.width;
    const f32 bottom = rectangle.y + rectangle.height;

    std::vector<vec2> points;
    points.reserve(static_cast<std::size_t>(4 * (count + 1)));

    auto addPoint = [&points](const vec2 point) {
        if (points.empty() || points.back() != point) points.push_back(point);
    };

    auto addArc = [&](const vec2 center, const f32 startDegrees, const f32 endDegrees) {
        for (i32 i = 0; i <= count; ++i) {
            const f32 t = static_cast<f32>(i) / static_cast<f32>(count);
            const f32 angle = (startDegrees + ((endDegrees - startDegrees) * t)) * kDegreesToRadians;
            addPoint(vec2(center.x + (radius * std::cos(angle)),
                          center.y + (radius * std::sin(angle))));
        }
    };

    addArc(vec2(left + radius, top + radius), 180.0f, 270.0f);
    addArc(vec2(right - radius, top + radius), 270.0f, 360.0f);
    addArc(vec2(right - radius, bottom - radius), 0.0f, 90.0f);
    addArc(vec2(left + radius, bottom - radius), 90.0f, 180.0f);

    return points;
}

void AddRoundedRectangle(const Rectangle rectangle, const f32 roundness, const i32 segments,
                         const Color color) {
    if ((rectangle.width <= 0.0f) || (rectangle.height <= 0.0f)) return;

    const std::vector<vec2> points = RoundedRectanglePoints(rectangle, roundness, segments);
    if (points.size() < 3) return;

    AddPolygonFill(std::span<const vec2>(points), std::span<const std::span<const vec2>>{}, color);
}

Texture2d* FontTextureFor(Render2dDevice& device, const Font& font) {
    const Image& atlas = font.getAtlas();
    if (atlas.isEmpty() || (atlas.getWidth() <= 0) || (atlas.getHeight() <= 0)) return nullptr;

    const FontKind kind = font.getKind();
    const u8*      data = atlas.getData();

    auto [entry, inserted] = device.fontTextures.try_emplace(&font);
    FontTexture& cached = entry->second;

    if (!inserted && cached.texture.isValid() && (cached.atlas == &atlas) &&
        (cached.data == data) && (cached.width == atlas.getWidth()) &&
        (cached.height == atlas.getHeight()) && (cached.kind == kind)) {
        return &cached.texture;
    }

    cached.atlas  = &atlas;
    cached.data   = data;
    cached.width  = atlas.getWidth();
    cached.height = atlas.getHeight();
    cached.kind   = kind;

    TextureOptions options;
    options.wrapS    = TextureWrap::ClampToEdge;
    options.wrapT    = TextureWrap::ClampToEdge;
    options.minFilter = TextureFilter::Linear;
    options.magFilter = TextureFilter::Linear;
    options.mipmaps   = kind == FontKind::Bitmap ? MipmapMode::Linear
                                                 : MipmapMode::None;
    options.isSrgb    = false;

    try {
        if (kind != FontKind::Bitmap) {
            cached.texture = Texture2d::FromImage(atlas, options);
        } else {
            // Bitmap-Font: Deckung in den Alpha-Kanal, RGB bleibt weiss.
            const i32 channels = atlas.getChannelCount();
            const i32 coverageChannel = channels >= 4 ? 3 : (channels == 2 ? 1 : 0);

            Image rgba(atlas.getWidth(), atlas.getHeight(), ImageFormat::Rgba);
            for (i32 y = 0; y < atlas.getHeight(); ++y) {
                for (i32 x = 0; x < atlas.getWidth(); ++x) {
                    const u8 coverage =
                        atlas.getChannel(x, y, std::min(coverageChannel, channels - 1));
                    rgba.setChannel(x, y, 0, 255);
                    rgba.setChannel(x, y, 1, 255);
                    rgba.setChannel(x, y, 2, 255);
                    rgba.setChannel(x, y, 3, coverage);
                }
            }

            cached.texture = Texture2d::FromImage(rgba, options);
        }
    } catch (const std::exception& error) {
        SLOGW << "Render2d: Font-Textur konnte nicht erzeugt werden: " << error.what();
        cached.texture = Texture2d{};
        return nullptr;
    }

    return cached.texture.isValid() ? &cached.texture : nullptr;
}

void AddTexturedQuad(const vec2 topLeft, const vec2 size, const vec2 uvMin, const vec2 uvMax,
                     const Color color, const f32 mode) {
    const u32 baseVertex = static_cast<u32>(VertexCount());

    AddVertex(topLeft, vec2(0.0f), color, mode, uvMin);
    AddVertex(vec2(topLeft.x + size.x, topLeft.y), vec2(0.0f), color, mode,
              vec2(uvMax.x, uvMin.y));
    AddVertex(vec2(topLeft.x + size.x, topLeft.y + size.y), vec2(0.0f), color, mode, uvMax);
    AddVertex(vec2(topLeft.x, topLeft.y + size.y), vec2(0.0f), color, mode,
              vec2(uvMin.x, uvMax.y));

    AddIndex(baseVertex + 0);
    AddIndex(baseVertex + 1);
    AddIndex(baseVertex + 2);
    AddIndex(baseVertex + 0);
    AddIndex(baseVertex + 2);
    AddIndex(baseVertex + 3);
}

void AddSpriteQuad(const Texture2d& texture, const Rectangle source, const vec2 position,
                   const vec2 size, const vec2 origin, const f32 rotationDegrees,
                   const Color tint, const bool flipX, const bool flipY) {
    const f32 textureWidth  = static_cast<f32>(texture.getWidth());
    const f32 textureHeight = static_cast<f32>(texture.getHeight());

    if ((textureWidth <= 0.0f) || (textureHeight <= 0.0f)) return;
    if ((source.width <= 0.0f) || (source.height <= 0.0f)) return;
    if ((size.x <= 0.0f) || (size.y <= 0.0f)) return;

    vec2 uvMin(source.x / textureWidth, source.y / textureHeight);
    vec2 uvMax((source.x + source.width) / textureWidth,
               (source.y + source.height) / textureHeight);

    if (flipX) std::swap(uvMin.x, uvMax.x);
    if (flipY) std::swap(uvMin.y, uvMax.y);

    const f32  rotation = rotationDegrees * kDegreesToRadians;
    const f32  cosR     = std::cos(rotation);
    const f32  sinR     = std::sin(rotation);
    const vec2 originPx(origin.x * size.x, origin.y * size.y);

    constexpr std::array<vec2, 4> corners = {
        vec2(0.0f, 0.0f), vec2(1.0f, 0.0f), vec2(1.0f, 1.0f), vec2(0.0f, 1.0f),
    };

    const u32 baseVertex = static_cast<u32>(VertexCount());
    const u32 baseIndex  = static_cast<u32>(IndexCount());

    for (const vec2& corner : corners) {
        const vec2 local = (corner * size) - originPx;
        const vec2 rotated((local.x * cosR) + (local.y * sinR),
                           (-local.x * sinR) + (local.y * cosR));
        const vec2 uv = uvMin + ((uvMax - uvMin) * corner);

        AddVertex(position + originPx + rotated, vec2(0.0f), tint, 4.0f, uv);
    }

    AddIndex(baseVertex + 0);
    AddIndex(baseVertex + 1);
    AddIndex(baseVertex + 2);
    AddIndex(baseVertex + 0);
    AddIndex(baseVertex + 2);
    AddIndex(baseVertex + 3);

    AddCommand(false, baseVertex, 4, baseIndex, 6, nullptr, &texture);
}

void AddSprite(const Sprite& sprite, const vec2 position, const f32 rotationDegrees) {
    if (!sprite.isValid()) return;

    // Beim Sprite ist position der Bezugspunkt (Drehpunkt), nicht die linke
    // obere Ecke. AddSpriteQuad erwartet die linke obere Ecke.
    const vec2 size   = sprite.getSize();
    const vec2 origin = sprite.getOrigin();
    const vec2 topLeft(position.x - (origin.x * size.x), position.y - (origin.y * size.y));

    AddSpriteQuad(sprite.getTexture(), sprite.getSourceRect(), topLeft, size, origin,
                  rotationDegrees, sprite.getTint(), sprite.isFlippedX(),
                  sprite.isFlippedY());
}

// Ein CPU-Mesh als 2D-Geometrie. UVs und Vertex-Farben bleiben erhalten, tint
// wirkt multiplikativ. Ohne Textur zeichnet mode 0 die Vertex-Farben.
void AddMesh2d(const Mesh& mesh, const Texture2d* texture, const mat3& transform,
               const Color tint) {
    const auto& vertices = mesh.getVertices();
    const auto& indices = mesh.getIndices();
    if (vertices.empty() || indices.empty()) return;

    const u32 baseVertex = static_cast<u32>(VertexCount());
    const u32 baseIndex  = static_cast<u32>(IndexCount());
    const f32 mode = texture != nullptr ? 4.0f : 0.0f;

    for (const MeshVertex& vertex : vertices) {
        const vec3& position = vertex.getPosition();
        const vec3 transformed = transform * vec3(position.x, position.y, 1.0f);
        const Color color = Color::FromVec4(tint.toVec4() * vertex.getColor());
        AddVertex(vec2(transformed.x, transformed.y), vec2(0.0f), color, mode,
                  vertex.getUv());
    }

    for (const u32 index : indices) {
        AddIndex(baseVertex + index);
    }

    AddCommand(false, baseVertex, static_cast<u32>(VertexCount()) - baseVertex, baseIndex,
               static_cast<u32>(IndexCount()) - baseIndex, nullptr, texture);
}

void AddText(const Font& font, const std::string_view text, const vec2 position,
             const f32 pixelSize, const Color color) {
    if (!font.isValid() || (pixelSize <= 0.0f)) return;

    const Image& atlas = font.getAtlas();
    if ((atlas.getWidth() <= 0) || (atlas.getHeight() <= 0)) return;

    const FontMetrics& metrics = font.getMetrics();
    const f32          scale = pixelSize / metrics.size;
    const f32          atlasWidth = static_cast<f32>(atlas.getWidth());
    const f32          atlasHeight = static_cast<f32>(atlas.getHeight());
    const f32          mode = font.isMsdf() ? 3.25f : (font.isSdf() ? 3.0f : 2.0f);

    const u32 baseVertex = static_cast<u32>(VertexCount());
    const u32 baseIndex  = static_cast<u32>(IndexCount());

    f32                 penX = position.x;
    f32                 baseline = position.y + (metrics.ascent * scale);
    std::optional<u32>  previous;
    bool                anyGlyph = false;

    for (const u32 codepoint : DecodeUtf8(text)) {
        if (codepoint == '\n') {
            penX = position.x;
            baseline += metrics.lineHeight * scale;
            previous.reset();
            continue;
        }

        if (codepoint == '\r') continue;

        if (codepoint == '\t') {
            const Glyph* space = font.getGlyph(' ');
            const f32 advance = space != nullptr ? space->advance : font.getMissingAdvance();
            penX += advance * 4.0f * scale;
            previous.reset();
            continue;
        }

        if (previous.has_value()) penX += font.kerning(*previous, codepoint) * scale;

        const Glyph* glyph = font.getGlyph(codepoint);
        if ((glyph != nullptr) && (glyph->atlas.width > 0.0f) && (glyph->atlas.height > 0.0f)) {
            vec2 topLeft(penX + (glyph->bearing.x * scale),
                         baseline - (glyph->bearing.y * scale));
            if (g_textPixelSnap) {
                topLeft.x = std::round(topLeft.x);
                topLeft.y = std::round(topLeft.y);
            }
            const vec2 size(glyph->atlas.width * scale, glyph->atlas.height * scale);
            const vec2 uvMin(glyph->atlas.x / atlasWidth, glyph->atlas.y / atlasHeight);
            const vec2 uvMax((glyph->atlas.x + glyph->atlas.width) / atlasWidth,
                             (glyph->atlas.y + glyph->atlas.height) / atlasHeight);

            AddTexturedQuad(topLeft, size, uvMin, uvMax, color, mode);
            anyGlyph = true;
        }

        const f32 advance = glyph != nullptr ? glyph->advance : font.getMissingAdvance();
        penX += advance * scale;
        previous = codepoint;
    }

    if (anyGlyph) {
        AddCommand(false, baseVertex, static_cast<u32>(VertexCount()) - baseVertex, baseIndex,
                   static_cast<u32>(IndexCount()) - baseIndex, &font);
    }
}

void AssignDepths(Batch2d& batch) {
    const std::size_t count = detail::Batch2dAccess::CommandCount(batch);

    for (std::size_t i = 0; i < count; ++i) {
        const f32 depth = (count == 1)
                              ? 0.5f
                              : 0.999f - (0.998f * (static_cast<f32>(i) /
                                                    static_cast<f32>(count - 1)));

        const std::size_t firstVertex = detail::Batch2dAccess::CommandFirstVertex(batch, i);
        const std::size_t vertexCount = detail::Batch2dAccess::CommandVertexCount(batch, i);

        for (std::size_t vertex = firstVertex; vertex < firstVertex + vertexCount; ++vertex) {
            detail::Batch2dAccess::SetDepth(batch, vertex, depth);
        }
    }
}

void RenderBatch(Batch2d& batch, const mat3& transform, const bool clearDepth,
                 Render2dStats& stats) {
    const std::size_t commandCount = detail::Batch2dAccess::CommandCount(batch);
    if (commandCount == 0) return;

    Render2dDevice* device = DeviceForCurrentContext();
    if (device == nullptr) return;

    stats = {};
    stats.commands = static_cast<u32>(commandCount);
    stats.vertices = static_cast<u64>(detail::Batch2dAccess::VertexCount(batch));
    stats.indices = static_cast<u64>(detail::Batch2dAccess::IndexCount(batch));
    for (std::size_t i = 0; i < commandCount; ++i) {
        const Render2dCommandKind kind = detail::Batch2dAccess::CommandKind(batch, i);
        switch (kind) {
            case Render2dCommandKind::Shape:    ++stats.shapeCommands; break;
            case Render2dCommandKind::Line:     ++stats.lineCommands; break;
            case Render2dCommandKind::Textured: ++stats.texturedCommands; break;
            case Render2dCommandKind::Text:     ++stats.textCommands; break;
        }

        if (!detail::Batch2dAccess::CommandLines(batch, i)) {
            stats.triangles +=
                static_cast<u64>(detail::Batch2dAccess::CommandIndexCount(batch, i)) / 3u;
        }
    }

    // Kein fremdes Programm aktiv lassen: sowohl das Clear als auch das
    // spaetere Umschalten der VAO wuerde sonst eine Shader-Neukompilierung
    // ausloesen ("... being recompiled based on GL state").
    Shader::Unbind();

    GLState& state = GetGLState();

    if (clearDepth) {
        // Farbe bleibt erhalten: der naechste 2D-Batch liegt ueber dem
        // vorherigen. Innerhalb des Batches bleibt die Per-Command-Tiefe aktiv.
        state.setDepthMask(true);
        glClear(GL_DEPTH_BUFFER_BIT);
    }

    GLint viewport[4] = {};
    glGetIntegerv(GL_VIEWPORT, viewport);

    f32 screenWidth  = static_cast<f32>(viewport[2]);
    f32 screenHeight = static_cast<f32>(viewport[3]);

    if ((screenWidth <= 0.0f) || (screenHeight <= 0.0f)) {
        if (const Window* window = GetCurrentWindow()) {
            const ivec2 framebuffer = window->getFramebufferSize();
            screenWidth  = static_cast<f32>(framebuffer.x);
            screenHeight = static_cast<f32>(framebuffer.y);
        }
    }

    if ((screenWidth <= 0.0f) || (screenHeight <= 0.0f)) return;

    const std::size_t vertexCount = detail::Batch2dAccess::VertexCount(batch);
    const std::size_t indexCount  = detail::Batch2dAccess::IndexCount(batch);

    const std::size_t vertexBytes = vertexCount * detail::Batch2dAccess::VertexStride();
    const std::size_t indexBytes  = indexCount * sizeof(u32);

    // Der Batch-Cache haelt die Geometrie auf der GPU. Gleiche Revision bedeutet:
    // dasselbe Batch, dieselben Vertex- und Index-Daten, kein Upload noetig.
    const u64 uploadsBefore = device->geometryUploads;
    const u64 hitsBefore = device->geometryCacheHits;

    const u64 contentHash = detail::Batch2dAccess::ContentHash(batch);

    Render2dDevice::GeometryCache& geometry =
        AcquireGeometryCache(*device, batch);
    geometry.lastUse = ++device->geometryFrame;

    const u64 revision = detail::Batch2dAccess::Revision(batch);
    const bool unchanged = geometry.contentHash == contentHash &&
                           geometry.vertexCount == vertexCount &&
                           geometry.indexCount == indexCount &&
                           geometry.vertexCapacity >= vertexCount &&
                           geometry.indexCapacity >= indexCount;

    if (unchanged) {
        ++device->geometryCacheHits;
    } else {
        if (vertexCount > geometry.vertexCapacity) {
            geometry.vertexCapacity =
                std::max(vertexCount, std::max<std::size_t>(geometry.vertexCapacity * 2u, 1024u));
            glNamedBufferData(geometry.vbo,
                              static_cast<GLsizeiptr>(geometry.vertexCapacity *
                                                      detail::Batch2dAccess::VertexStride()),
                              nullptr, GL_DYNAMIC_DRAW);
        }
        if (indexCount > geometry.indexCapacity) {
            geometry.indexCapacity =
                std::max(indexCount, std::max<std::size_t>(geometry.indexCapacity * 2u, 2048u));
            glNamedBufferData(geometry.ebo,
                              static_cast<GLsizeiptr>(geometry.indexCapacity * sizeof(u32)),
                              nullptr, GL_DYNAMIC_DRAW);
        }
        if (vertexBytes != 0u) {
            glNamedBufferSubData(geometry.vbo, 0, static_cast<GLsizeiptr>(vertexBytes),
                                 detail::Batch2dAccess::VertexData(batch));
        }
        if (indexBytes != 0u) {
            glNamedBufferSubData(geometry.ebo, 0, static_cast<GLsizeiptr>(indexBytes),
                                 detail::Batch2dAccess::IndexData(batch));
        }

        geometry.revision = revision;
        geometry.contentHash = contentHash;
        geometry.vertexCount = vertexCount;
        geometry.indexCount = indexCount;
        ++device->geometryUploads;
    }

    const u32 vertexArray = geometry.vao;
    glVertexArrayVertexBuffer(vertexArray, 0, geometry.vbo, 0,
                              static_cast<GLsizei>(detail::Batch2dAccess::VertexStride()));
    glVertexArrayElementBuffer(vertexArray, geometry.ebo);

    // Zustand und VAO vor dem ersten glUseProgram setzen. Wird die VAO erst
    // nach dem Binden des Programms umgeschaltet, kompiliert der Treiber den
    // Vertex-Shader erneut, weil sich die Attributbelegung unterscheidet.
    const GLStateStats stateBefore = state.getStats();
    GpuTimer& timer = device->frameTimer;

    PipelineState pipeline;
    pipeline.depthTest = true;
    pipeline.depthWrite = true;
    pipeline.depthFunc = GL_LEQUAL;
    pipeline.blend = true;
    pipeline.blendSource = GL_SRC_ALPHA;
    pipeline.blendDestination = GL_ONE_MINUS_SRC_ALPHA;
    pipeline.cullFace = false;
    state.applyPipeline(pipeline);
    state.bindVertexArray(vertexArray);

    const bool timed = timer.begin();

    const Shader& shader = device->shader;
    shader.use();
    shader.setUniform("uViewport", vec2(screenWidth, screenHeight));
    shader.setUniform("uTransform", transform);
    shader.setUniform("uTexture", 0);

    const auto draw = [](const GLenum primitive, const std::vector<GLsizei>& counts,
                         const std::vector<const void*>& offsets) {
        if (counts.empty()) return;

        if (glMultiDrawElements != nullptr) {
            glMultiDrawElements(primitive, counts.data(), GL_UNSIGNED_INT, offsets.data(),
                                static_cast<GLsizei>(counts.size()));
            return;
        }

        for (std::size_t i = 0; i < counts.size(); ++i) {
            glDrawElements(primitive, counts[i], GL_UNSIGNED_INT, offsets[i]);
        }
    };

    const Font*               groupFont = nullptr;
    const Texture2d*          groupTexture = nullptr;
    GLenum                    groupPrimitive = 0;
    Render2dCommandKind       groupKind = Render2dCommandKind::Shape;
    std::vector<GLsizei>      groupCounts;
    std::vector<const void*> groupOffsets;
    groupCounts.reserve(commandCount);
    groupOffsets.reserve(commandCount);
    const void* lastDrawnTexture = nullptr;

    const auto flush = [&] {
        if (groupCounts.empty()) return;

        bool canDraw = true;

        if (groupFont != nullptr) {
            if (Texture2d* texture = FontTextureFor(*device, *groupFont)) {
                texture->use(0);
            } else {
                canDraw = false;
            }
        } else if (groupTexture != nullptr) {
            if (groupTexture->isValid()) {
                groupTexture->use(0);
            } else {
                canDraw = false;
            }
        }

        if (canDraw) {
            const void* textureKey =
                groupFont != nullptr ? static_cast<const void*>(groupFont)
                                     : static_cast<const void*>(groupTexture);
            if (textureKey != lastDrawnTexture) {
                ++stats.textureSwitches;
                lastDrawnTexture = textureKey;
            }
            if (groupPrimitive == GL_LINES && glLineWidth != nullptr) glLineWidth(1.0f);
            draw(groupPrimitive, groupCounts, groupOffsets);
            ++stats.batches;
            switch (groupKind) {
                case Render2dCommandKind::Shape:    ++stats.shapeBatches; break;
                case Render2dCommandKind::Line:     ++stats.lineBatches; break;
                case Render2dCommandKind::Textured: ++stats.texturedBatches; break;
                case Render2dCommandKind::Text:     ++stats.textBatches; break;
            }
            stats.drawCalls += glMultiDrawElements != nullptr
                                   ? 1u
                                   : static_cast<u32>(groupCounts.size());
        }

        groupCounts.clear();
        groupOffsets.clear();
    };

    for (std::size_t i = 0; i < commandCount; ++i) {
        const Font*      font = detail::Batch2dAccess::CommandFont(batch, i);
        const Texture2d* texture = detail::Batch2dAccess::CommandTexture(batch, i);
        const GLenum     primitive =
            detail::Batch2dAccess::CommandLines(batch, i) ? GL_LINES : GL_TRIANGLES;
        const Render2dCommandKind kind = detail::Batch2dAccess::CommandKind(batch, i);

        if ((font != groupFont) || (texture != groupTexture) || (primitive != groupPrimitive) ||
            (kind != groupKind)) {
            flush();
            groupFont = font;
            groupTexture = texture;
            groupPrimitive = primitive;
            groupKind = kind;
        }

        const auto offset = reinterpret_cast<const void*>(
            static_cast<std::uintptr_t>(detail::Batch2dAccess::CommandFirstIndex(batch, i)) *
            sizeof(u32));

        groupCounts.push_back(
            static_cast<GLsizei>(detail::Batch2dAccess::CommandIndexCount(batch, i)));
        groupOffsets.push_back(offset);
    }

    flush();

    if (timed) {
        timer.end();
    }
    f32 gpuMilliseconds = 0.0f;
    if (timer.resolve(gpuMilliseconds)) {
        stats.gpuTimeMs = gpuMilliseconds;
    } else {
        stats.gpuTimeMs = timer.getLastMilliseconds();
    }

    const GLStateStats stateAfter = state.getStats();
    stats.stateChanges = stateAfter.stateChanges - stateBefore.stateChanges;

    stats.geometryUploads = device->geometryUploads - uploadsBefore;
    stats.geometryCacheHits = device->geometryCacheHits - hitsBefore;

    // Programm vor der VAO loesen, sonst sieht der Treiber beim Unbind der VAO
    // eine andere Attributbelegung und kompiliert den Vertex-Shader neu.
    Shader::Unbind();
    state.bindVertexArray(0);
}

}  // namespace

void Batch2d::clear() {
    m_vertices.clear();
    m_indices.clear();
    m_commands.clear();
    m_revision = 0u;
}

Render2dCommandKind Batch2d::getCommandKind(const std::size_t command) const noexcept {
    if (command >= m_commands.size()) return Render2dCommandKind::Shape;
    return m_commands[command].kind;
}

Batch2d& GetDefaultBatch2d() {
    static Batch2d batch;
    return batch;
}

Render2d& GetDefaultRender2d() {
    static Render2d renderer;
    return renderer;
}

const Render2dStats& GetLastRender2dStats() { return GetDefaultRender2d().getStats(); }

std::string FormatRender2dStats(const Render2dStats& stats) {
    std::string out;
    out += "2d draw=" + std::to_string(stats.drawCalls);
    out += " cmd=" + std::to_string(stats.commands);
    out += " vert=" + std::to_string(stats.vertices);
    out += " idx=" + std::to_string(stats.indices);
    out += " tri=" + std::to_string(stats.triangles);
    out += " tex=" + std::to_string(stats.textureSwitches);
    out += " upload=" + std::to_string(stats.geometryUploads);
    out += " cache=" + std::to_string(stats.geometryCacheHits);
    return out;
}

Render2d::Render2d(Batch2d* batch) : m_batch(batch) {}

void Render2d::begin(Batch2d* batch, const mat3& transform, const bool clearDepth) {
    if (m_active) {
        SLOGW << "Render2d::begin: Rendering laeuft bereits";
        return;
    }

    if (g_collectingBatch != nullptr) {
        SLOGW << "Render2d::begin: Batch wird noch gesammelt (EndBatch2d fehlt)";
        return;
    }

    Batch2d* target = batch;
    if (target == nullptr && m_batch != nullptr) target = m_batch;
    if (target == nullptr) target = &GetDefaultBatch2d();

    m_transform   = transform;
    m_clearDepth  = clearDepth;
    m_activeBatch = target;
    m_active      = true;
}

void Render2d::begin(const mat3& transform) { begin(nullptr, transform, true); }

void Render2d::end() {
    if (!m_active) {
        SLOGW << "Render2d::end: kein aktives Rendering";
        return;
    }

    if (m_activeBatch != nullptr) {
        m_stats = {};
        if (!m_activeBatch->isEmpty()) {
            RenderBatch(*m_activeBatch, m_transform, m_clearDepth, m_stats);
        }
    }

    m_activeBatch = nullptr;
    m_active      = false;
}

void BeginBatch2d(Batch2d* batch) {
    if (g_collectingBatch != nullptr) EndBatch2d();

    Batch2d* target = batch != nullptr ? batch : &GetDefaultBatch2d();

    target->clear();
    detail::Batch2dAccess::SetCollecting(*target, true);
    g_collectingBatch = target;
    g_warnedNoCollection = false;
}

void AppendBatch2d(Batch2d* batch) {
    if (g_collectingBatch != nullptr) return;

    Batch2d* target = batch != nullptr ? batch : &GetDefaultBatch2d();

    detail::Batch2dAccess::SetCollecting(*target, true);
    g_collectingBatch = target;
    g_warnedNoCollection = false;
}

void EndBatch2d() {
    if (g_collectingBatch == nullptr) {
        SLOGW << "EndBatch2d: kein aktiver Batch";
        return;
    }

    AssignDepths(*g_collectingBatch);
    detail::Batch2dAccess::SetCollecting(*g_collectingBatch, false);
    g_collectingBatch = nullptr;
}

void BeginRender2d(Batch2d* batch, const mat3& transform, const bool clearDepth) {
    GetDefaultRender2d().begin(batch, transform, clearDepth);
}

void BeginRender2d(const mat3& transform) { GetDefaultRender2d().begin(transform); }

void EndRender2d() { GetDefaultRender2d().end(); }

mat3 Translation2d(const vec2 offset) {
    // Spaltenmajor: dritte Spalte ist die Verschiebung.
    return mat3(1.0f, 0.0f, 0.0f,
                0.0f, 1.0f, 0.0f,
                offset.x, offset.y, 1.0f);
}

mat3 Rotation2d(const f32 degrees) {
    const f32 radians = degrees * kDegreesToRadians;
    const f32 cosine  = std::cos(radians);
    const f32 sine    = std::sin(radians);

    // y zeigt nach unten: positives Vorzeichen dreht optisch gegen den
    // Uhrzeigersinn.
    return mat3(cosine, -sine, 0.0f,
                sine, cosine, 0.0f,
                0.0f, 0.0f, 1.0f);
}

mat3 Scaling2d(const vec2 scale) {
    return mat3(scale.x, 0.0f, 0.0f,
                0.0f, scale.y, 0.0f,
                0.0f, 0.0f, 1.0f);
}

void SetTextPixelSnap(const bool enabled) { g_textPixelSnap = enabled; }

bool IsTextPixelSnap() { return g_textPixelSnap; }

void DrawText(const Font& font, const std::string_view text, const vec2 position,
              const f32 pixelSize, const Color color) {
    Collect([&] { AddText(font, text, position, pixelSize, color); });
}

void DrawText(const std::string_view text, const vec2 position, const f32 pixelSize,
              const Color color) {
    if (g_defaultFont.isValid()) {
        DrawText(g_defaultFont, text, position, pixelSize, color);
        return;
    }

    static bool warned = false;
    if (!warned) {
        SLOGW << "DrawText: kein Default-Font vorhanden";
        warned = true;
    }
}

void DrawRectangle(const Rectangle rectangle, const Color color) {
    Collect([&] { AddRectangle(rectangle, color); });
}

void DrawRectangle(const f32 x, const f32 y, const f32 width, const f32 height, const Color color) {
    DrawRectangle(Rectangle{x, y, width, height}, color);
}

void DrawRectangleRounded(const Rectangle rectangle, const f32 roundness, const Color color,
                          const i32 segments) {
    Collect([&] { AddRoundedRectangle(rectangle, roundness, segments, color); });
}

void DrawRectangleRoundedLines(const Rectangle rectangle, const f32 roundness, const Color color,
                               const f32 thickness, const i32 segments) {
    DrawRectangleRoundedLines(rectangle, roundness, color, ThicknessStyle(thickness), segments);
}

void DrawRectangleRoundedLines(const Rectangle rectangle, const f32 roundness, const Color color,
                               const LineStyle& style, const i32 segments) {
    if ((rectangle.width <= 0.0f) || (rectangle.height <= 0.0f)) return;

    const std::vector<vec2> points = RoundedRectanglePoints(rectangle, roundness, segments);
    if (points.size() < 2) return;

    Collect([&] { AddLineLoop(std::span<const vec2>(points), true, style, color); });
}

void DrawCircle(const vec2 center, const f32 radius, const Color color) {
    DrawEllipse(center, radius, radius, 0.0f, color);
}

void DrawCircle(const f32 centerX, const f32 centerY, const f32 radius, const Color color) {
    DrawCircle(vec2(centerX, centerY), radius, color);
}

void DrawEllipse(const vec2 center, const f32 radiusX, const f32 radiusY, const Color color) {
    DrawEllipse(center, radiusX, radiusY, 0.0f, color);
}

void DrawEllipse(const vec2 center, const f32 radiusX, const f32 radiusY,
                 const f32 rotationDegrees, const Color color) {
    Collect([&] { AddEllipseFill(center, radiusX, radiusY, rotationDegrees, color); });
}

void DrawTriangle(const vec2 a, const vec2 b, const vec2 c, const Color color) {
    Collect([&] { AddTriangleGeometry(a, b, c, color); });
}

void DrawPolygon(const std::span<const vec2> points, const Color color) {
    DrawPolygon(points, std::span<const std::span<const vec2>>{}, color);
}

void DrawPolygon(const std::span<const vec2> outline,
                 const std::span<const std::span<const vec2>> holes, const Color color) {
    Collect([&] { AddPolygonFill(outline, holes, color); });
}

void DrawLine(const vec2 from, const vec2 to, const Color color, const f32 thickness) {
    const LineStyle style = ThicknessStyle(thickness);
    Collect([&] { AddLine(from, to, style, color); });
}

void DrawLine(const vec2 from, const vec2 to, const Color color, const LineStyle& style) {
    Collect([&] { AddLine(from, to, style, color); });
}

void DrawPolyline(const std::span<const vec2> points, const Color color, const f32 thickness) {
    const LineStyle style = ThicknessStyle(thickness);
    Collect([&] { AddPolyline(points, style, color); });
}

void DrawPolyline(const std::span<const vec2> points, const Color color, const LineStyle& style) {
    Collect([&] { AddPolyline(points, style, color); });
}

void DrawBezierSpline(const std::span<const vec2> points, const Color color,
                      const f32 thickness, const i32 segmentsPerCurve) {
    const LineStyle style = ThicknessStyle(thickness);
    Collect([&] { AddBezierSpline(points, style, color, segmentsPerCurve); });
}

void DrawBezierSpline(const std::span<const vec2> points, const Color color,
                      const LineStyle& style, const i32 segmentsPerCurve) {
    Collect([&] { AddBezierSpline(points, style, color, segmentsPerCurve); });
}

void DrawCatmullRomSpline(const std::span<const vec2> points, const Color color,
                          const f32 thickness, const i32 segmentsPerCurve) {
    const LineStyle style = ThicknessStyle(thickness);
    Collect([&] { AddCatmullRomSpline(points, style, color, segmentsPerCurve); });
}

void DrawCatmullRomSpline(const std::span<const vec2> points, const Color color,
                          const LineStyle& style, const i32 segmentsPerCurve) {
    Collect([&] { AddCatmullRomSpline(points, style, color, segmentsPerCurve); });
}

void DrawTexture(const Texture2d& texture, const vec2 position, const Color tint) {
    if (!texture.isValid()) return;

    const Rectangle source{0.0f, 0.0f, static_cast<f32>(texture.getWidth()),
                           static_cast<f32>(texture.getHeight())};

    DrawTexture(texture, source,
                Rectangle{position.x, position.y, source.width, source.height}, vec2(0.0f),
                0.0f, tint);
}

void DrawTexture(const Texture2d& texture, const Rectangle source, const vec2 position,
                 const Color tint) {
    if ((source.width <= 0.0f) || (source.height <= 0.0f)) return;

    DrawTexture(texture, source,
                Rectangle{position.x, position.y, source.width, source.height}, vec2(0.0f),
                0.0f, tint);
}

void DrawTexture(const Texture2d& texture, const Rectangle source, const Rectangle destination,
                 const vec2 origin, const f32 rotationDegrees, const Color tint) {
    if (!texture.isValid()) return;

    Collect([&] {
        AddSpriteQuad(texture, source, vec2(destination.x, destination.y),
                      vec2(destination.width, destination.height), origin, rotationDegrees, tint,
                      false, false);
    });
}

void DrawSprite(const Sprite& sprite, const vec2 position, const f32 rotationDegrees) {
    if (!sprite.isValid()) return;

    Collect([&] { AddSprite(sprite, position, rotationDegrees); });
}

void DrawMesh2d(const Mesh& mesh, const Texture2d& texture, const mat3& transform,
                const Color tint) {
    Collect([&] { AddMesh2d(mesh, &texture, transform, tint); });
}

void DrawMesh2d(const Mesh& mesh, const mat3& transform, const Color tint) {
    Collect([&] { AddMesh2d(mesh, nullptr, transform, tint); });
}

void DrawRectangleLines(const Rectangle rectangle, const Color color, const f32 thickness) {
    DrawRectangleLines(rectangle, color, ThicknessStyle(thickness));
}

void DrawRectangleLines(const Rectangle rectangle, const Color color, const LineStyle& style) {
    if ((rectangle.width <= 0.0f) || (rectangle.height <= 0.0f)) return;

    const std::array<vec2, 4> points = {
        vec2(rectangle.x, rectangle.y),
        vec2(rectangle.x + rectangle.width, rectangle.y),
        vec2(rectangle.x + rectangle.width, rectangle.y + rectangle.height),
        vec2(rectangle.x, rectangle.y + rectangle.height),
    };

    Collect([&] { AddLineLoop(points, true, style, color); });
}

void DrawCircleLines(const vec2 center, const f32 radius, const Color color, const f32 thickness) {
    DrawEllipseLines(center, radius, radius, 0.0f, color, ThicknessStyle(thickness));
}

void DrawCircleLines(const vec2 center, const f32 radius, const Color color,
                     const LineStyle& style) {
    DrawEllipseLines(center, radius, radius, 0.0f, color, style);
}

void DrawEllipseLines(const vec2 center, const f32 radiusX, const f32 radiusY, const Color color,
                      const f32 thickness) {
    DrawEllipseLines(center, radiusX, radiusY, 0.0f, color, ThicknessStyle(thickness));
}

void DrawEllipseLines(const vec2 center, const f32 radiusX, const f32 radiusY, const Color color,
                      const LineStyle& style) {
    DrawEllipseLines(center, radiusX, radiusY, 0.0f, color, style);
}

void DrawEllipseLines(const vec2 center, const f32 radiusX, const f32 radiusY,
                      const f32 rotationDegrees, const Color color, const f32 thickness) {
    DrawEllipseLines(center, radiusX, radiusY, rotationDegrees, color, ThicknessStyle(thickness));
}

void DrawEllipseLines(const vec2 center, const f32 radiusX, const f32 radiusY,
                      const f32 rotationDegrees, const Color color, const LineStyle& style) {
    if ((radiusX <= 0.0f) || (radiusY <= 0.0f)) return;

    const i32 segments = EllipseSegments(radiusX, radiusY);
    const std::vector<vec2> points =
        EllipsePoints(center, radiusX, radiusY, rotationDegrees, segments);

    Collect([&] { AddLineLoop(points, true, style, color); });
}

void DrawTriangleLines(const vec2 a, const vec2 b, const vec2 c, const Color color,
                       const f32 thickness) {
    DrawTriangleLines(a, b, c, color, ThicknessStyle(thickness));
}

void DrawTriangleLines(const vec2 a, const vec2 b, const vec2 c, const Color color,
                       const LineStyle& style) {
    const std::array<vec2, 3> points = {a, b, c};
    Collect([&] { AddLineLoop(points, true, style, color); });
}

void DrawPolygonLines(const std::span<const vec2> points, const Color color, const f32 thickness) {
    DrawPolygonLines(points, color, ThicknessStyle(thickness));
}

void DrawPolygonLines(const std::span<const vec2> points, const Color color,
                      const LineStyle& style) {
    Collect([&] { AddLineLoop(points, true, style, color); });
}

void DrawPolygonLines(const std::span<const vec2> outline,
                      const std::span<const std::span<const vec2>> holes, const Color color,
                      const f32 thickness) {
    DrawPolygonLines(outline, holes, color, ThicknessStyle(thickness));
}

void DrawPolygonLines(const std::span<const vec2> outline,
                      const std::span<const std::span<const vec2>> holes, const Color color,
                      const LineStyle& style) {
    Collect([&] {
        AddLineLoop(outline, true, style, color);
        for (const std::span<const vec2> hole : holes) {
            AddLineLoop(hole, true, style, color);
        }
    });
}

}  // namespace sgl
