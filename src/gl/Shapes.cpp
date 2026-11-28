#include <sgl/Shapes.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <utility>
#include <vector>

#include <mapbox/earcut.hpp>

#include <sgl/Context.hpp>
#include <sgl/GL.hpp>
#include <sgl/Log.hpp>
#include <sgl/Shader.hpp>
#include <sgl/Window.hpp>

namespace sgl {

using namespace gl;

namespace {

constexpr f32 kPi = 3.14159265358979323846f;
constexpr f32 kDegreesToRadians = kPi / 180.0f;
constexpr f32 kEpsilon = 1e-6f;

struct BatchVertex {
    vec2 position;
    vec2 local;
    f32  depth;
    vec4 color;
    f32  mode;
};

struct DrawCommand {
    u32    firstVertex;
    u32    vertexCount;
    u32    firstIndex;
    u32    indexCount;
    GLenum primitive;
};

struct ShapeBatch {
    bool                    active{false};
    std::vector<BatchVertex> vertices;
    std::vector<u32>         indices;
    std::vector<DrawCommand> commands;
};

ShapeBatch& Batch() {
    static ShapeBatch batch;
    return batch;
}

struct ShapeRenderer {
    u64    contextId{0};
    Shader shader;
    u32    vertexArray{};
    u32    vertexBuffer{};
    u32    indexBuffer{};
};

// Shader und Puffer gelten pro OpenGL-Kontext; bewusst nicht freigegeben, weil
// GL-Objekte nicht nach der Kontextzerstoerung geloescht werden duerfen.
std::vector<std::unique_ptr<ShapeRenderer>>& Renderers() {
    static auto* renderers = new std::vector<std::unique_ptr<ShapeRenderer>>();
    return *renderers;
}

constexpr auto ShapeVertexShader = R"(
layout(location = 0) in vec2  aPosition;
layout(location = 1) in vec2  aLocal;
layout(location = 2) in float aDepth;
layout(location = 3) in vec4  aColor;
layout(location = 4) in float aMode;

uniform vec2 uViewport;

out vec2  vLocal;
out vec4  vColor;
out float vMode;

void main() {
    vLocal = aLocal;
    vColor = aColor;
    vMode  = aMode;

    gl_Position = vec4(((aPosition.x / uViewport.x) * 2.0) - 1.0,
                       1.0 - ((aPosition.y / uViewport.y) * 2.0),
                       (aDepth * 2.0) - 1.0,
                       1.0);
}
)";

constexpr auto ShapeFragmentShader = R"(
in vec2  vLocal;
in vec4  vColor;
in float vMode;

out vec4 fragColor;

void main() {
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

ShapeRenderer* RendererForCurrentContext() {
    Window* current = GetCurrentWindow();

    if ((current == nullptr) || (glCreateVertexArrays == nullptr)) {
        SLOGE << "DrawShape: kein aktiver OpenGL-Kontext (Window noetig)";
        return nullptr;
    }

    const u64 contextId = current->getWindowId();

    for (const std::unique_ptr<ShapeRenderer>& renderer : Renderers()) {
        if (renderer->contextId == contextId) return renderer.get();
    }

    auto renderer = std::make_unique<ShapeRenderer>();
    renderer->contextId = contextId;

    std::vector<StageSource> stages;
    StageSource vertex;
    vertex.stage = ShaderStage::Vertex;
    vertex.source = ShapeVertexShader;
    vertex.debugName = "shape vertex";
    StageSource fragment;
    fragment.stage = ShaderStage::Fragment;
    fragment.source = ShapeFragmentShader;
    fragment.debugName = "shape fragment";
    stages.push_back(std::move(vertex));
    stages.push_back(std::move(fragment));

    renderer->shader = Shader::FromSources(std::move(stages));
    if (!renderer->shader.isValid()) {
        SLOGE << "DrawShape: Shader laesst sich nicht bauen: " << renderer->shader.getLastError();
        return nullptr;
    }

    constexpr GLsizei     stride      = sizeof(BatchVertex);
    constexpr std::size_t offsetPos   = 0;
    constexpr std::size_t offsetLocal = offsetPos + sizeof(vec2);
    constexpr std::size_t offsetDepth = offsetLocal + sizeof(vec2);
    constexpr std::size_t offsetColor = offsetDepth + sizeof(f32);
    constexpr std::size_t offsetMode  = offsetColor + sizeof(vec4);

    glCreateVertexArrays(1, &renderer->vertexArray);
    glCreateBuffers(1, &renderer->vertexBuffer);
    glCreateBuffers(1, &renderer->indexBuffer);

    glVertexArrayVertexBuffer(renderer->vertexArray, 0, renderer->vertexBuffer, 0, stride);
    glVertexArrayElementBuffer(renderer->vertexArray, renderer->indexBuffer);

    glEnableVertexArrayAttrib(renderer->vertexArray, 0);
    glVertexArrayAttribFormat(renderer->vertexArray, 0, 2, GL_FLOAT, GL_FALSE,
                              static_cast<GLuint>(offsetPos));
    glVertexArrayAttribBinding(renderer->vertexArray, 0, 0);

    glEnableVertexArrayAttrib(renderer->vertexArray, 1);
    glVertexArrayAttribFormat(renderer->vertexArray, 1, 2, GL_FLOAT, GL_FALSE,
                              static_cast<GLuint>(offsetLocal));
    glVertexArrayAttribBinding(renderer->vertexArray, 1, 0);

    glEnableVertexArrayAttrib(renderer->vertexArray, 2);
    glVertexArrayAttribFormat(renderer->vertexArray, 2, 1, GL_FLOAT, GL_FALSE,
                              static_cast<GLuint>(offsetDepth));
    glVertexArrayAttribBinding(renderer->vertexArray, 2, 0);

    glEnableVertexArrayAttrib(renderer->vertexArray, 3);
    glVertexArrayAttribFormat(renderer->vertexArray, 3, 4, GL_FLOAT, GL_FALSE,
                              static_cast<GLuint>(offsetColor));
    glVertexArrayAttribBinding(renderer->vertexArray, 3, 0);

    glEnableVertexArrayAttrib(renderer->vertexArray, 4);
    glVertexArrayAttribFormat(renderer->vertexArray, 4, 1, GL_FLOAT, GL_FALSE,
                              static_cast<GLuint>(offsetMode));
    glVertexArrayAttribBinding(renderer->vertexArray, 4, 0);

    Renderers().push_back(std::move(renderer));
    return Renderers().back().get();
}

BatchVertex MakeVertex(const vec2 position, const vec2 local, const Color color, const f32 mode) {
    BatchVertex vertex{};
    vertex.position = position;
    vertex.local    = local;
    vertex.depth    = 0.0f;
    vertex.color    = color.toVec4();
    vertex.mode     = mode;
    return vertex;
}

u32 AddVertex(const BatchVertex& vertex) {
    const u32 index = static_cast<u32>(Batch().vertices.size());
    Batch().vertices.push_back(vertex);
    return index;
}

void AddCommand(const GLenum primitive, const u32 firstVertex, const u32 vertexCount,
                const u32 firstIndex, const u32 indexCount) {
    if (indexCount == 0) return;

    DrawCommand command{};
    command.firstVertex = firstVertex;
    command.vertexCount = vertexCount;
    command.firstIndex  = firstIndex;
    command.indexCount  = indexCount;
    command.primitive   = primitive;
    Batch().commands.push_back(command);
}

void AddQuad(const vec2 a, const vec2 b, const vec2 c, const vec2 d, const Color color) {
    const u32 baseVertex = static_cast<u32>(Batch().vertices.size());
    const u32 baseIndex  = static_cast<u32>(Batch().indices.size());

    AddVertex(MakeVertex(a, vec2(0.0f), color, 0.0f));
    AddVertex(MakeVertex(b, vec2(0.0f), color, 0.0f));
    AddVertex(MakeVertex(c, vec2(0.0f), color, 0.0f));
    AddVertex(MakeVertex(d, vec2(0.0f), color, 0.0f));

    Batch().indices.push_back(baseVertex + 0);
    Batch().indices.push_back(baseVertex + 1);
    Batch().indices.push_back(baseVertex + 2);
    Batch().indices.push_back(baseVertex + 0);
    Batch().indices.push_back(baseVertex + 2);
    Batch().indices.push_back(baseVertex + 3);

    AddCommand(GL_TRIANGLES, baseVertex, 4, baseIndex, 6);
}

void AddTriangleGeometry(const vec2 a, const vec2 b, const vec2 c, const Color color) {
    const vec2  ab = b - a;
    const vec2  ac = c - a;
    if (const f32 area = (ab.x * ac.y) - (ab.y * ac.x); std::abs(area) <= kEpsilon) return;

    const u32 baseVertex = static_cast<u32>(Batch().vertices.size());
    const u32 baseIndex  = static_cast<u32>(Batch().indices.size());

    AddVertex(MakeVertex(a, vec2(0.0f), color, 0.0f));
    AddVertex(MakeVertex(b, vec2(0.0f), color, 0.0f));
    AddVertex(MakeVertex(c, vec2(0.0f), color, 0.0f));

    Batch().indices.push_back(baseVertex + 0);
    Batch().indices.push_back(baseVertex + 1);
    Batch().indices.push_back(baseVertex + 2);

    AddCommand(GL_TRIANGLES, baseVertex, 3, baseIndex, 3);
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

    const i32             segments = EllipseSegments(radiusX, radiusY);
    const std::vector<vec2> points = EllipsePoints(center, radiusX, radiusY, rotationDegrees, segments);

    const u32 baseVertex = static_cast<u32>(Batch().vertices.size());
    const u32 baseIndex  = static_cast<u32>(Batch().indices.size());

    AddVertex(MakeVertex(center, vec2(0.0f), color, 1.0f));

    const f32 rotation = rotationDegrees * kDegreesToRadians;
    const f32 cosR     = std::cos(rotation);
    const f32 sinR     = std::sin(rotation);

    for (const vec2& point : points) {
        const vec2 offset(point.x - center.x, point.y - center.y);
        const vec2 unrotated((offset.x * cosR) + (offset.y * sinR),
                             (-offset.x * sinR) + (offset.y * cosR));
        const vec2 local(unrotated.x / radiusX, unrotated.y / radiusY);
        AddVertex(MakeVertex(point, local, color, 1.0f));
    }

    for (i32 i = 0; i < segments; ++i) {
        Batch().indices.push_back(baseVertex);
        Batch().indices.push_back(baseVertex + 1 + static_cast<u32>(i));
        Batch().indices.push_back(baseVertex + 1 + static_cast<u32>((i + 1) % segments));
    }

    AddCommand(GL_TRIANGLES, baseVertex, static_cast<u32>(segments + 1), baseIndex,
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

    const u32 baseVertex = static_cast<u32>(Batch().vertices.size());
    const u32 baseIndex  = static_cast<u32>(Batch().indices.size());

    u32 vertexCount = 0;
    for (const auto& ring : rings) {
        for (const auto& point : ring) {
            AddVertex(MakeVertex(vec2(static_cast<f32>(point[0]), static_cast<f32>(point[1])),
                                 vec2(0.0f), color, 0.0f));
            ++vertexCount;
        }
    }

    for (const u32 index : triangles) Batch().indices.push_back(baseVertex + index);

    AddCommand(GL_TRIANGLES, baseVertex, vertexCount, baseIndex,
               static_cast<u32>(triangles.size()));
}

void AppendThickSegment(const vec2 from, const vec2 to, const f32 thickness, const Color color) {
    const vec2 delta    = to - from;
    const f32  length   = std::sqrt((delta.x * delta.x) + (delta.y * delta.y));
    if (length <= kEpsilon) return;

    const vec2 direction(delta.x / length, delta.y / length);
    const vec2 normal(-direction.y, direction.x);
    const f32  half = thickness * 0.5f;

    const u32 baseVertex = static_cast<u32>(Batch().vertices.size());

    AddVertex(MakeVertex(from + (normal * half), vec2(0.0f), color, 0.0f));
    AddVertex(MakeVertex(from - (normal * half), vec2(0.0f), color, 0.0f));
    AddVertex(MakeVertex(to - (normal * half), vec2(0.0f), color, 0.0f));
    AddVertex(MakeVertex(to + (normal * half), vec2(0.0f), color, 0.0f));

    Batch().indices.push_back(baseVertex + 0);
    Batch().indices.push_back(baseVertex + 1);
    Batch().indices.push_back(baseVertex + 2);
    Batch().indices.push_back(baseVertex + 0);
    Batch().indices.push_back(baseVertex + 2);
    Batch().indices.push_back(baseVertex + 3);
}

void AddLineLoop(const std::span<const vec2> points, const bool closed, const f32 thickness,
                 const Color color) {
    if (points.size() < 2) return;

    const f32 lineWidth = thickness > 0.0f ? thickness : 1.0f;
    const std::size_t segmentCount = closed ? points.size() : points.size() - 1;

    if (lineWidth <= 1.0f) {
        const u32 baseVertex = static_cast<u32>(Batch().vertices.size());
        const u32 baseIndex  = static_cast<u32>(Batch().indices.size());

        for (const vec2& point : points) {
            AddVertex(MakeVertex(point, vec2(0.0f), color, 0.0f));
        }

        for (std::size_t i = 0; i < segmentCount; ++i) {
            Batch().indices.push_back(baseVertex + static_cast<u32>(i));
            Batch().indices.push_back(baseVertex + static_cast<u32>((i + 1) % points.size()));
        }

        AddCommand(GL_LINES, baseVertex, static_cast<u32>(points.size()), baseIndex,
                   static_cast<u32>(segmentCount * 2));
    } else {
        const u32 baseVertex = static_cast<u32>(Batch().vertices.size());
        const u32 baseIndex  = static_cast<u32>(Batch().indices.size());

        for (std::size_t i = 0; i < segmentCount; ++i) {
            AppendThickSegment(points[i], points[(i + 1) % points.size()], lineWidth, color);
        }

        AddCommand(GL_TRIANGLES, baseVertex,
                   static_cast<u32>(Batch().vertices.size()) - baseVertex, baseIndex,
                   static_cast<u32>(Batch().indices.size()) - baseIndex);
    }
}

void AddLine(const vec2 from, const vec2 to, const f32 thickness, const Color color) {
    const f32 lineWidth = thickness > 0.0f ? thickness : 1.0f;
    const vec2 delta    = to - from;
    if ((delta.x * delta.x) + (delta.y * delta.y) <= kEpsilon) return;

    if (lineWidth <= 1.0f) {
        const u32 baseVertex = static_cast<u32>(Batch().vertices.size());
        const u32 baseIndex  = static_cast<u32>(Batch().indices.size());

        AddVertex(MakeVertex(from, vec2(0.0f), color, 0.0f));
        AddVertex(MakeVertex(to, vec2(0.0f), color, 0.0f));

        Batch().indices.push_back(baseVertex + 0);
        Batch().indices.push_back(baseVertex + 1);

        AddCommand(GL_LINES, baseVertex, 2, baseIndex, 2);
    } else {
        const u32 baseVertex = static_cast<u32>(Batch().vertices.size());
        const u32 baseIndex  = static_cast<u32>(Batch().indices.size());

        AppendThickSegment(from, to, lineWidth, color);

        AddCommand(GL_TRIANGLES, baseVertex,
                   static_cast<u32>(Batch().vertices.size()) - baseVertex, baseIndex,
                   static_cast<u32>(Batch().indices.size()) - baseIndex);
    }
}

void AddPolyline(const std::span<const vec2> points, const f32 thickness, const Color color) {
    if (points.size() < 2) return;

    if (const f32 lineWidth = thickness > 0.0f ? thickness : 1.0f; lineWidth <= 1.0f) {
        const u32 baseVertex = static_cast<u32>(Batch().vertices.size());
        const u32 baseIndex  = static_cast<u32>(Batch().indices.size());

        for (const vec2& point : points) {
            AddVertex(MakeVertex(point, vec2(0.0f), color, 0.0f));
        }

        for (std::size_t i = 0; i + 1 < points.size(); ++i) {
            Batch().indices.push_back(baseVertex + static_cast<u32>(i));
            Batch().indices.push_back(baseVertex + static_cast<u32>(i + 1));
        }

        AddCommand(GL_LINES, baseVertex, static_cast<u32>(points.size()), baseIndex,
                   static_cast<u32>((points.size() - 1) * 2));
    } else {
        const u32 baseVertex = static_cast<u32>(Batch().vertices.size());
        const u32 baseIndex  = static_cast<u32>(Batch().indices.size());

        for (std::size_t i = 0; i + 1 < points.size(); ++i) {
            AppendThickSegment(points[i], points[i + 1], lineWidth, color);
        }

        AddCommand(GL_TRIANGLES, baseVertex,
                   static_cast<u32>(Batch().vertices.size()) - baseVertex, baseIndex,
                   static_cast<u32>(Batch().indices.size()) - baseIndex);
    }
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

template <typename Function>
void QueueOrFlush(Function&& function) {
    const bool standalone = !Batch().active;

    if (standalone) BeginShapes();
    function();
    if (standalone) EndShapes();
}

void AssignDepths() {
    ShapeBatch& batch = Batch();
    const std::size_t count = batch.commands.size();

    for (std::size_t i = 0; i < count; ++i) {
        const f32 depth = (count == 1)
                              ? 0.5f
                              : 0.999f - (0.998f * (static_cast<f32>(i) /
                                                    static_cast<f32>(count - 1)));

        const DrawCommand& command = batch.commands[i];
        for (u32 vertex = command.firstVertex; vertex < command.firstVertex + command.vertexCount;
             ++vertex) {
            batch.vertices[vertex].depth = depth;
        }
    }
}

void FlushBatch() {
    ShapeBatch& batch = Batch();
    if (batch.commands.empty()) return;

    const ShapeRenderer* renderer = RendererForCurrentContext();
    if (renderer == nullptr) return;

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

    AssignDepths();

    glNamedBufferData(renderer->vertexBuffer,
                      static_cast<GLsizeiptr>(batch.vertices.size() * sizeof(BatchVertex)),
                      batch.vertices.data(), GL_DYNAMIC_DRAW);
    glNamedBufferData(renderer->indexBuffer,
                      static_cast<GLsizeiptr>(batch.indices.size() * sizeof(u32)),
                      batch.indices.data(), GL_DYNAMIC_DRAW);

    const Shader& shader = renderer->shader;
    shader.use();
    shader.setUniform("uViewport", vec2(screenWidth, screenHeight));

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glBindVertexArray(renderer->vertexArray);

    std::vector<GLsizei>       triangleCounts;
    std::vector<const void*>   triangleIndices;
    std::vector<GLsizei>       lineCounts;
    std::vector<const void*>   lineIndices;

    triangleCounts.reserve(batch.commands.size());
    triangleIndices.reserve(batch.commands.size());
    lineCounts.reserve(batch.commands.size());
    lineIndices.reserve(batch.commands.size());

    for (const DrawCommand& command : batch.commands) {
        const auto offset = reinterpret_cast<const void*>(
            static_cast<std::uintptr_t>(command.firstIndex) * sizeof(u32));
        const auto count = static_cast<GLsizei>(command.indexCount);

        if (command.primitive == GL_TRIANGLES) {
            triangleCounts.push_back(count);
            triangleIndices.push_back(offset);
        } else if (command.primitive == GL_LINES) {
            lineCounts.push_back(count);
            lineIndices.push_back(offset);
        }
    }

    auto draw = [](const GLenum primitive, const std::vector<GLsizei>& counts,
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

    draw(GL_TRIANGLES, triangleCounts, triangleIndices);

    if (glLineWidth != nullptr) glLineWidth(1.0f);
    draw(GL_LINES, lineCounts, lineIndices);

    glBindVertexArray(0);
}

}  // namespace

void BeginShapes() {
    if (Batch().active) EndShapes();

    Batch().active = true;
    Batch().vertices.clear();
    Batch().indices.clear();
    Batch().commands.clear();
}

void EndShapes() {
    ShapeBatch& batch = Batch();
    if (!batch.active && batch.commands.empty()) return;

    FlushBatch();

    batch.active = false;
    batch.vertices.clear();
    batch.indices.clear();
    batch.commands.clear();
}

void DrawRectangle(const Rectangle rectangle, const Color color) {
    QueueOrFlush([&] { AddRectangle(rectangle, color); });
}

void DrawRectangle(const f32 x, const f32 y, const f32 width, const f32 height, const Color color) {
    DrawRectangle(Rectangle{x, y, width, height}, color);
}

void DrawRectangleRounded(const Rectangle rectangle, const f32 roundness, const Color color,
                          const i32 segments) {
    QueueOrFlush([&] { AddRoundedRectangle(rectangle, roundness, segments, color); });
}

void DrawRectangleRoundedLines(const Rectangle rectangle, const f32 roundness, const Color color,
                               const f32 thickness, const i32 segments) {
    if ((rectangle.width <= 0.0f) || (rectangle.height <= 0.0f)) return;

    const std::vector<vec2> points = RoundedRectanglePoints(rectangle, roundness, segments);
    if (points.size() < 2) return;

    QueueOrFlush([&] { AddLineLoop(std::span<const vec2>(points), true, thickness, color); });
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
    QueueOrFlush([&] { AddEllipseFill(center, radiusX, radiusY, rotationDegrees, color); });
}

void DrawTriangle(const vec2 a, const vec2 b, const vec2 c, const Color color) {
    QueueOrFlush([&] { AddTriangleGeometry(a, b, c, color); });
}

void DrawPolygon(const std::span<const vec2> points, const Color color) {
    DrawPolygon(points, std::span<const std::span<const vec2>>{}, color);
}

void DrawPolygon(const std::span<const vec2> outline,
                 const std::span<const std::span<const vec2>> holes, const Color color) {
    QueueOrFlush([&] { AddPolygonFill(outline, holes, color); });
}

void DrawLine(const vec2 from, const vec2 to, const Color color, const f32 thickness) {
    QueueOrFlush([&] { AddLine(from, to, thickness, color); });
}

void DrawPolyline(const std::span<const vec2> points, const Color color, const f32 thickness) {
    QueueOrFlush([&] { AddPolyline(points, thickness, color); });
}

void DrawRectangleLines(const Rectangle rectangle, const Color color, const f32 thickness) {
    if ((rectangle.width <= 0.0f) || (rectangle.height <= 0.0f)) return;

    const std::array<vec2, 4> points = {
        vec2(rectangle.x, rectangle.y),
        vec2(rectangle.x + rectangle.width, rectangle.y),
        vec2(rectangle.x + rectangle.width, rectangle.y + rectangle.height),
        vec2(rectangle.x, rectangle.y + rectangle.height),
    };

    QueueOrFlush([&] { AddLineLoop(points, true, thickness, color); });
}

void DrawCircleLines(const vec2 center, const f32 radius, const Color color, const f32 thickness) {
    DrawEllipseLines(center, radius, radius, 0.0f, color, thickness);
}

void DrawEllipseLines(const vec2 center, const f32 radiusX, const f32 radiusY, const Color color,
                      const f32 thickness) {
    DrawEllipseLines(center, radiusX, radiusY, 0.0f, color, thickness);
}

void DrawEllipseLines(const vec2 center, const f32 radiusX, const f32 radiusY,
                      const f32 rotationDegrees, const Color color, const f32 thickness) {
    if ((radiusX <= 0.0f) || (radiusY <= 0.0f)) return;

    const i32 segments = EllipseSegments(radiusX, radiusY);
    const std::vector<vec2> points =
        EllipsePoints(center, radiusX, radiusY, rotationDegrees, segments);

    QueueOrFlush([&] { AddLineLoop(points, true, thickness, color); });
}

void DrawTriangleLines(const vec2 a, const vec2 b, const vec2 c, const Color color,
                       const f32 thickness) {
    const std::array<vec2, 3> points = {a, b, c};
    QueueOrFlush([&] { AddLineLoop(points, true, thickness, color); });
}

void DrawPolygonLines(const std::span<const vec2> points, const Color color, const f32 thickness) {
    QueueOrFlush([&] { AddLineLoop(points, true, thickness, color); });
}

void DrawPolygonLines(const std::span<const vec2> outline,
                      const std::span<const std::span<const vec2>> holes, const Color color,
                      const f32 thickness) {
    QueueOrFlush([&] {
        AddLineLoop(outline, true, thickness, color);
        for (const std::span<const vec2> hole : holes) {
            AddLineLoop(hole, true, thickness, color);
        }
    });
}

}  // namespace sgl
