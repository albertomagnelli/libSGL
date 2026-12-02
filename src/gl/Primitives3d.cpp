#include "Primitives3d.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace sgl::detail {

namespace {

constexpr f32 kPi = 3.14159265358979323846f;
constexpr f32 kTwoPi = 2.0f * kPi;

u32 AddVertex(Mesh& mesh, const vec3 position, const vec3 normal, const vec2 uv,
              const vec3 tangent = vec3(1.0f, 0.0f, 0.0f)) {
    MeshVertex vertex;
    vertex.setPosition(position);
    vertex.setNormal(normal);
    vertex.setUv(uv);
    vertex.setTangent(vec4(tangent, 1.0f));

    mesh.getVertices().push_back(vertex);
    return static_cast<u32>(mesh.getVertices().size() - 1);
}

void AddTriangle(Mesh& mesh, const u32 a, const u32 b, const u32 c) {
    mesh.getIndices().push_back(a);
    mesh.getIndices().push_back(b);
    mesh.getIndices().push_back(c);
}

void AddQuad(Mesh& mesh, const vec3 p0, const vec3 p1, const vec3 p2, const vec3 p3,
             const vec3 normal, const vec3 tangent) {
    const auto base = static_cast<u32>(mesh.getVertices().size());
    AddVertex(mesh, p0, normal, vec2(0.0f, 0.0f), tangent);
    AddVertex(mesh, p1, normal, vec2(1.0f, 0.0f), tangent);
    AddVertex(mesh, p2, normal, vec2(1.0f, 1.0f), tangent);
    AddVertex(mesh, p3, normal, vec2(0.0f, 1.0f), tangent);
    AddTriangle(mesh, base + 0, base + 2, base + 1);
    AddTriangle(mesh, base + 0, base + 3, base + 2);
}

vec3 SafeNormalize(const vec3 value, const vec3 fallback = vec3(0.0f, 1.0f, 0.0f)) {
    const f32 length = glm::length(value);
    return length > 1e-8f ? value / length : fallback;
}

Mesh BuildPlane() {
    Mesh mesh;
    mesh.setName("Plane");

    constexpr auto h = 0.5f;
    AddQuad(mesh, {-h, 0.0f, -h}, {h, 0.0f, -h}, {h, 0.0f, h}, {-h, 0.0f, h},
            {0.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f});

    return mesh;
}

Mesh BuildCube() {
    Mesh mesh;
    mesh.setName("Cube");

    constexpr auto h = 0.5f;

    AddQuad(mesh, {h, -h, h}, {h, -h, -h}, {h, h, -h}, {h, h, h}, {1, 0, 0}, {0, 1, 0});
    AddQuad(mesh, {-h, -h, -h}, {-h, -h, h}, {-h, h, h}, {-h, h, -h}, {-1, 0, 0}, {0, 1, 0});

    AddQuad(mesh, {-h, h, h}, {h, h, h}, {h, h, -h}, {-h, h, -h}, {0, 1, 0}, {1, 0, 0});
    AddQuad(mesh, {-h, -h, -h}, {h, -h, -h}, {h, -h, h}, {-h, -h, h}, {0, -1, 0}, {1, 0, 0});

    AddQuad(mesh, {-h, -h, h}, {h, -h, h}, {h, h, h}, {-h, h, h}, {0, 0, 1}, {1, 0, 0});
    AddQuad(mesh, {h, -h, -h}, {-h, -h, -h}, {-h, h, -h}, {h, h, -h}, {0, 0, -1}, {1, 0, 0});

    return mesh;
}

Mesh BuildTetrahedron() {
    Mesh mesh;
    mesh.setName("Tetrahedron");

    const f32 scale = 0.5f / std::sqrt(3.0f);
    const std::array<vec3, 4> p = {
        vec3(1, 1, 1) * scale,
        vec3(1, -1, -1) * scale,
        vec3(-1, 1, -1) * scale,
        vec3(-1, -1, 1) * scale,
    };

    constexpr std::array<std::array<u32, 3>, 4> faces = {{
        {0, 1, 2}, {0, 3, 1}, {0, 2, 3}, {1, 3, 2},
    }};

    for (const auto& face : faces) {
        const vec3 a = p[face[0]];
        const vec3 b = p[face[1]];
        const vec3 c = p[face[2]];
        const vec3 normal = SafeNormalize(glm::cross(b - a, c - a));

        const u32 base = static_cast<u32>(mesh.getVertices().size());
        AddVertex(mesh, a, normal, vec2(0.0f, 0.0f));
        AddVertex(mesh, b, normal, vec2(1.0f, 0.0f));
        AddVertex(mesh, c, normal, vec2(0.5f, 1.0f));
        AddTriangle(mesh, base + 0, base + 1, base + 2);
    }

    return mesh;
}

Mesh BuildSphere(const u32 segments, const u32 rings) {
    Mesh mesh;
    mesh.setName("Sphere");

    const u32 safeSegments = std::max(segments, 3u);
    const u32 safeRings = std::max(rings, 2u);

    for (u32 ring = 0; ring <= safeRings; ++ring) {
        const f32 theta = kPi * static_cast<f32>(ring) / static_cast<f32>(safeRings);
        const f32 sinTheta = std::sin(theta);
        const f32 cosTheta = std::cos(theta);

        for (u32 segment = 0; segment <= safeSegments; ++segment) {
            constexpr auto radius = 0.5f;
            const f32 phi = kTwoPi * static_cast<f32>(segment) / static_cast<f32>(safeSegments);
            const vec3 normal(sinTheta * std::cos(phi), cosTheta, sinTheta * std::sin(phi));
            const vec3 tangent = SafeNormalize(
                vec3(-sinTheta * std::sin(phi), 0.0f, sinTheta * std::cos(phi)), vec3(1, 0, 0));

            AddVertex(mesh, normal * radius, normal,
                      vec2(static_cast<f32>(segment) / static_cast<f32>(safeSegments),
                           static_cast<f32>(ring) / static_cast<f32>(safeRings)),
                      tangent);
        }
    }

    const u32 stride = safeSegments + 1;
    for (u32 ring = 0; ring < safeRings; ++ring) {
        for (u32 segment = 0; segment < safeSegments; ++segment) {
            const u32 a = ring * stride + segment;
            const u32 b = a + 1;
            const u32 c = a + stride;
            const u32 d = c + 1;

            AddTriangle(mesh, a, c, b);
            AddTriangle(mesh, b, c, d);
        }
    }

    return mesh;
}

Mesh BuildCone(const u32 segments) {
    Mesh mesh;
    mesh.setName("Cone");

    const u32 safeSegments = std::max(segments, 3u);
    constexpr auto radius = 0.5f;
    constexpr auto bottom = -0.5f;

    for (u32 i = 0; i < safeSegments; ++i) {
        constexpr auto top = 0.5f;
        const f32 phi0 = kTwoPi * static_cast<f32>(i) / static_cast<f32>(safeSegments);
        const f32 phi1 = kTwoPi * static_cast<f32>(i + 1) / static_cast<f32>(safeSegments);
        const f32 mid = (phi0 + phi1) * 0.5f;

        const vec3 p0(std::cos(phi0) * radius, bottom, std::sin(phi0) * radius);
        const vec3 p1(std::cos(phi1) * radius, bottom, std::sin(phi1) * radius);
        constexpr vec3 apex(0.0f, top, 0.0f);
        const vec3 normal = SafeNormalize(vec3(std::cos(mid), radius, std::sin(mid)));

        const auto base = static_cast<u32>(mesh.getVertices().size());
        AddVertex(mesh, p0, normal, vec2(static_cast<f32>(i) / static_cast<f32>(safeSegments), 0.0f));
        AddVertex(mesh, p1, normal,
                  vec2(static_cast<f32>(i + 1) / static_cast<f32>(safeSegments), 0.0f));
        AddVertex(mesh, apex, normal, vec2(0.5f, 1.0f));
        AddTriangle(mesh, base + 0, base + 2, base + 1);
    }

    // Boden
    const u32 center = AddVertex(mesh, {0.0f, bottom, 0.0f}, {0, -1, 0}, {0.5f, 0.5f});
    for (u32 i = 0; i < safeSegments; ++i) {
        const f32 phi0 = kTwoPi * static_cast<f32>(i) / static_cast<f32>(safeSegments);
        const f32 phi1 = kTwoPi * static_cast<f32>(i + 1) / static_cast<f32>(safeSegments);

        const u32 a = AddVertex(mesh, {std::cos(phi0) * radius, bottom, std::sin(phi0) * radius},
                                {0, -1, 0}, {0.5f, 0.5f});
        const u32 b = AddVertex(mesh, {std::cos(phi1) * radius, bottom, std::sin(phi1) * radius},
                                {0, -1, 0}, {0.5f, 0.5f});
        AddTriangle(mesh, center, a, b);
    }

    return mesh;
}

Mesh BuildCylinder(const u32 segments) {
    Mesh mesh;
    mesh.setName("Cylinder");

    const u32 safeSegments = std::max(segments, 3u);
    constexpr auto radius = 0.5f;
    constexpr auto bottom = -0.5f;
    constexpr auto top = 0.5f;

    for (u32 i = 0; i < safeSegments; ++i) {
        const f32 phi0 = kTwoPi * static_cast<f32>(i) / static_cast<f32>(safeSegments);
        const f32 phi1 = kTwoPi * static_cast<f32>(i + 1) / static_cast<f32>(safeSegments);

        const vec3 n0(std::cos(phi0), 0.0f, std::sin(phi0));
        const vec3 n1(std::cos(phi1), 0.0f, std::sin(phi1));

        const u32 base = static_cast<u32>(mesh.getVertices().size());
        AddVertex(mesh, n0 * radius + vec3(0, bottom, 0), n0, {0.0f, 0.0f});
        AddVertex(mesh, n1 * radius + vec3(0, bottom, 0), n1, {1.0f, 0.0f});
        AddVertex(mesh, n1 * radius + vec3(0, top, 0), n1, {1.0f, 1.0f});
        AddVertex(mesh, n0 * radius + vec3(0, top, 0), n0, {0.0f, 1.0f});

        AddTriangle(mesh, base + 0, base + 1, base + 2);
        AddTriangle(mesh, base + 0, base + 2, base + 3);
    }

    const u32 topCenter = AddVertex(mesh, {0.0f, top, 0.0f}, {0, 1, 0}, {0.5f, 0.5f});
    const u32 bottomCenter = AddVertex(mesh, {0.0f, bottom, 0.0f}, {0, -1, 0}, {0.5f, 0.5f});

    for (u32 i = 0; i < safeSegments; ++i) {
        const f32 phi0 = kTwoPi * static_cast<f32>(i) / static_cast<f32>(safeSegments);
        const f32 phi1 = kTwoPi * static_cast<f32>(i + 1) / static_cast<f32>(safeSegments);

        const u32 ta = AddVertex(mesh, {std::cos(phi0) * radius, top, std::sin(phi0) * radius},
                                 {0, 1, 0}, {0.5f, 0.5f});
        const u32 tb = AddVertex(mesh, {std::cos(phi1) * radius, top, std::sin(phi1) * radius},
                                 {0, 1, 0}, {0.5f, 0.5f});
        AddTriangle(mesh, topCenter, ta, tb);

        const u32 ba = AddVertex(mesh, {std::cos(phi0) * radius, bottom, std::sin(phi0) * radius},
                                 {0, -1, 0}, {0.5f, 0.5f});
        const u32 bb = AddVertex(mesh, {std::cos(phi1) * radius, bottom, std::sin(phi1) * radius},
                                 {0, -1, 0}, {0.5f, 0.5f});
        AddTriangle(mesh, bottomCenter, bb, ba);
    }

    return mesh;
}

Mesh BuildPyramid() {
    Mesh mesh;
    mesh.setName("Pyramid");

    constexpr auto h = 0.5f;
    constexpr std::array<vec3, 4> base = {
        vec3(-h, -h, -h), vec3(h, -h, -h), vec3(h, -h, h), vec3(-h, -h, h),
    };
    constexpr vec3 apex(0.0f, h, 0.0f);

    for (u32 i = 0; i < 4; ++i) {
        const vec3 a = base[i];
        const vec3 b = base[(i + 1) % 4];
        // Der Basisring läuft von oben gesehen im Uhrzeigersinn, deshalb
        // ergibt (apex - a) x (b - a) die nach außen zeigende Normale.
        const vec3 normal = SafeNormalize(glm::cross(apex - a, b - a));

        const auto start = static_cast<u32>(mesh.getVertices().size());
        AddVertex(mesh, a, normal, {0.0f, 0.0f});
        AddVertex(mesh, b, normal, {1.0f, 0.0f});
        AddVertex(mesh, apex, normal, {0.5f, 1.0f});
        AddTriangle(mesh, start + 0, start + 2, start + 1);
    }

    AddQuad(mesh, base[3], base[2], base[1], base[0], {0, -1, 0}, {1, 0, 0});

    return mesh;
}

Mesh BuildTorus(const u32 majorSegments, const u32 minorSegments) {
    Mesh mesh;
    mesh.setName("Torus");

    const u32 safeMajor = std::max(majorSegments, 3u);
    const u32 safeMinor = std::max(minorSegments, 3u);

    // Keine doppelten Nahtvertices: die Ringe werden über Modulo verbunden.
    for (u32 i = 0; i < safeMajor; ++i) {
        const f32 u = kTwoPi * static_cast<f32>(i) / static_cast<f32>(safeMajor);
        const f32 cosU = std::cos(u);
        const f32 sinU = std::sin(u);

        for (u32 j = 0; j < safeMinor; ++j) {
            constexpr auto minorRadius = 0.15f;
            constexpr auto majorRadius = 0.35f;
            const f32 v = kTwoPi * static_cast<f32>(j) / static_cast<f32>(safeMinor);
            const f32 cosV = std::cos(v);
            const f32 sinV = std::sin(v);

            const vec3 normal(cosV * cosU, sinV, cosV * sinU);
            const vec3 position((majorRadius + minorRadius * cosV) * cosU,
                                minorRadius * sinV,
                                (majorRadius + minorRadius * cosV) * sinU);
            const vec3 tangent = SafeNormalize(vec3(-sinU, 0.0f, cosU));

            AddVertex(mesh, position, normal,
                      vec2(static_cast<f32>(i) / static_cast<f32>(safeMajor),
                           static_cast<f32>(j) / static_cast<f32>(safeMinor)),
                      tangent);
        }
    }

    const u32 stride = safeMinor;
    for (u32 i = 0; i < safeMajor; ++i) {
        const u32 nextI = (i + 1) % safeMajor;
        for (u32 j = 0; j < safeMinor; ++j) {
            const u32 nextJ = (j + 1) % safeMinor;

            const u32 a = i * stride + j;
            const u32 b = nextI * stride + j;
            const u32 c = nextI * stride + nextJ;
            const u32 d = i * stride + nextJ;

            AddTriangle(mesh, a, b, d);
            AddTriangle(mesh, b, c, d);
        }
    }

    return mesh;
}

Mesh BuildKnot(const u32 segments, const u32 tubeSegments, const u32 p, const u32 q) {
    Mesh mesh;
    mesh.setName("Knot");

    const u32 safeSegments = std::max(segments, 8u);
    const u32 safeTube = std::max(tubeSegments, 3u);
    const f32 pp = static_cast<f32>(std::max(p, 1u));
    const f32 qq = static_cast<f32>(std::max(q, 1u));

    const auto curve = [pp, qq](const f32 t) {
        const f32 cu = std::cos(pp * t);
        const f32 su = std::sin(pp * t);
        const f32 cv = std::cos(qq * t);
        return vec3((2.0f + cv) * cu, std::sin(qq * t), (2.0f + cv) * su) * 0.25f;
    };

    // Geschlossener Schlauch: keine doppelten Nahtvertices.
    for (u32 i = 0; i < safeSegments; ++i) {
        constexpr auto epsilon = 0.001f;
        const f32 t = kTwoPi * static_cast<f32>(i) / static_cast<f32>(safeSegments);
        const vec3 center = curve(t);
        const vec3 tangent = SafeNormalize(curve(t + epsilon) - curve(t - epsilon));

        vec3 up(0.0f, 1.0f, 0.0f);
        if (std::abs(glm::dot(tangent, up)) > 0.99f) up = vec3(1.0f, 0.0f, 0.0f);

        const vec3 normal = SafeNormalize(glm::cross(tangent, up));
        const vec3 binormal = glm::cross(tangent, normal);

        for (u32 j = 0; j < safeTube; ++j) {
            constexpr auto tubeRadius = 0.075f;
            const f32 v = kTwoPi * static_cast<f32>(j) / static_cast<f32>(safeTube);
            const vec3 ringNormal = std::cos(v) * normal + std::sin(v) * binormal;
            const vec3 position = center + ringNormal * tubeRadius;

            AddVertex(mesh, position, ringNormal,
                      vec2(static_cast<f32>(i) / static_cast<f32>(safeSegments),
                           static_cast<f32>(j) / static_cast<f32>(safeTube)),
                      tangent);
        }
    }

    const u32 stride = safeTube;
    for (u32 i = 0; i < safeSegments; ++i) {
        const u32 nextI = (i + 1) % safeSegments;
        for (u32 j = 0; j < safeTube; ++j) {
            const u32 nextJ = (j + 1) % safeTube;

            const u32 a = i * stride + j;
            const u32 b = nextI * stride + j;
            const u32 c = nextI * stride + nextJ;
            const u32 d = i * stride + nextJ;

            AddTriangle(mesh, a, b, d);
            AddTriangle(mesh, b, c, d);
        }
    }

    // Auf Ausdehnung 1 skalieren (maximale Koordinate auf 0.5).
    f32 maximum = 0.0f;
    for (const MeshVertex& vertex : mesh.getVertices()) {
        const vec3& position = vertex.getPosition();
        maximum = std::max({maximum, std::abs(position.x), std::abs(position.y), std::abs(position.z)});
    }
    if (maximum > 1e-6f) {
        const f32 scale = 0.5f / maximum;
        for (MeshVertex& vertex : mesh.getVertices()) {
            vertex.setPosition(vertex.getPosition() * scale);
        }
    }

    return mesh;
}

Mesh Build(const PrimitiveKey& key) {
    switch (key.type) {
    case PrimitiveType::Plane: return BuildPlane();
    case PrimitiveType::Cube: return BuildCube();
    case PrimitiveType::Tetrahedron: return BuildTetrahedron();
    case PrimitiveType::Sphere: return BuildSphere(key.a, key.b);
    case PrimitiveType::Cone: return BuildCone(key.a);
    case PrimitiveType::Cylinder: return BuildCylinder(key.a);
    case PrimitiveType::Pyramid: return BuildPyramid();
    case PrimitiveType::Torus: return BuildTorus(key.a, key.b);
    case PrimitiveType::Knot: return BuildKnot(key.a, key.b, key.c, key.d);
    }
    return BuildCube();
}

}  // namespace

std::size_t PrimitiveKeyHash::operator()(const PrimitiveKey& key) const noexcept {
    auto hash = static_cast<std::size_t>(key.type);

    const auto mix = [&hash](const u32 value) {
        hash ^= static_cast<std::size_t>(value) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
    };

    mix(key.a);
    mix(key.b);
    mix(key.c);
    mix(key.d);
    return hash;
}

const Mesh& GetPrimitiveMesh(const PrimitiveKey& key) {
    static std::unordered_map<PrimitiveKey, std::unique_ptr<Mesh>, PrimitiveKeyHash> cache;

    if (const auto found = cache.find(key); found != cache.end()) return *found->second;

    auto mesh = std::make_unique<Mesh>(Build(key));
    Mesh& result = *mesh;
    cache.emplace(key, std::move(mesh));
    return result;
}

}  // namespace sgl::detail
