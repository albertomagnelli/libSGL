#include <sgl/engine/RenderSystem.hpp>

#include <sgl/engine/RenderInstance.hpp>
#include <sgl/engine/RenderSort.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <vector>

#include <sgl/Render2d.hpp>
#include <sgl/TextLayout.hpp>
#include <sgl/Render3d.hpp>
#include <sgl/Window.hpp>

namespace sgl::engine {
namespace {

const Camera* FindPrimaryCamera(const scene::Scene& scene, const bool is3d) {
    const Camera* primary = nullptr;
    const Camera* fallback = nullptr;
    scene.world.each([&](flecs::entity entity, Camera& camera) {
        (void)entity;
        if (camera.is3d != is3d) return;
        if (camera.primary) {
            if (primary == nullptr) primary = &camera;
        } else if (fallback == nullptr) {
            fallback = &camera;
        }
    });
    return primary != nullptr ? primary : fallback;
}

vec2 ViewportSize() {
    return vec2(static_cast<f32>(std::max(GetScreenWidth(), 1)),
                static_cast<f32>(std::max(GetScreenHeight(), 1)));
}

bool SameMatrix(const mat4& a, const mat4& b) {
    constexpr f32 kEpsilon = 1e-5f;
    for (i32 column = 0; column < 4; ++column) {
        for (i32 row = 0; row < 4; ++row) {
            if (std::abs(a[column][row] - b[column][row]) > kEpsilon) return false;
        }
    }
    return true;
}

// Standardmaterial fuer 3D-Text ohne eigenes Material. Die gemeinsame Instanz
// haelt den Material-Cache klein.
std::shared_ptr<Material>& DefaultTextMaterial(std::shared_ptr<Material>& material) {
    if (!material) {
        material = std::make_shared<Material>();
        material->setAlbedo(Color{240, 240, 240, 255});
        material->setRoughness(0.7f);
    }
    return material;
}

}  // namespace

void RenderSystem::collectCameras(const scene::Scene& scene, const vec2 viewport) {
    m_settings.camera = Camera3d{};

    if (const Camera* camera = FindPrimaryCamera(scene, true)) {
        m_settings.camera = camera->camera3d;
    }

    m_view2d = mat3(1.0f);
    if (const Camera* camera = FindPrimaryCamera(scene, false)) {
        if (!camera->pixelSpace) {
            m_view2d = camera->camera2d.viewMatrix(
                viewport.x > 0.0f && viewport.y > 0.0f ? viewport : ViewportSize());
        }
    }
}

void RenderSystem::collectLights(const scene::Scene& scene) {
    m_settings.lights = {};
    m_settings.lightCount = 0;
    m_settings.shadowLight = DirectionalLight{};

    bool hasDirectional = false;
    scene.world.each([&](flecs::entity entity, Light& light) {
        (void)entity;
        if (light.data.type == LightType::Directional && !hasDirectional) {
            m_settings.shadowLight.direction = light.data.direction;
            m_settings.shadowLight.color = light.data.color;
            m_settings.shadowLight.intensity = light.data.intensity;
            hasDirectional = true;
            return;
        }

        if (m_settings.lightCount < m_settings.lights.size()) {
            m_settings.lights[m_settings.lightCount++] = light.data;
        }
    });
}

void RenderSystem::collectMeshes(scene::Scene& scene, flecs::world* stage) {
    m_extract.onExtract(scene, stage);

    // Statische Texte zuerst: sie gehoeren zum persistenten Batch und sind Teil
    // seiner Aenderungserkennung.
    collectStaticText3d(scene);

    const mat4 view = m_settings.camera.viewMatrix();
    rebuildStaticBatch3d(view);

    std::vector<MeshDraw> draws;
    std::vector<MeshSortKey> keys;
    draws.reserve(m_extract.dynamicCount());
    keys.reserve(m_extract.dynamicCount());

    const auto addRecord = [&](const RenderInstanceRecord& record) {
        if (record.mesh == nullptr) return;

        const vec3 worldPosition(record.transform[3]);
        const f32 viewDepth = (view * vec4(worldPosition, 1.0f)).z;
        const bool transparent = record.material != nullptr && record.material->isTransparent();

        draws.push_back(MeshDraw{record.mesh, record.material, record.transform, record.meshId,
                                 record.materialId, record.group, record.kind});
        keys.push_back(MeshSortKey{transparent, viewDepth});
    };

    for (const RenderInstanceRecord& record : m_extract.dynamicBuffer().records()) {
        addRecord(record);
    }

    m_batch3d.clear();
    BeginBatch3d(&m_batch3d);
    for (const std::size_t index : SortMeshIndices(keys)) {
        const MeshDraw& draw = draws[index];
        m_batch3d.addInstance(*draw.mesh, draw.transform, draw.material, draw.meshId,
                              draw.materialId, draw.group, draw.kind);
    }

    collectText3d(scene);
    EndBatch3d();
}

void RenderSystem::rebuildStaticBatch3d(const mat4& view) {
    if (m_staticBatchValid && m_staticBatchRevision == m_extract.staticRevision() &&
        m_staticTextSignature == m_staticTextSignatureCached &&
        SameMatrix(m_staticBatchView, view)) {
        return;
    }

    std::vector<MeshDraw> draws;
    std::vector<MeshSortKey> keys;
    draws.reserve(m_extract.staticCount() + m_staticTextDraws.size());
    keys.reserve(m_extract.staticCount() + m_staticTextDraws.size());

    const auto addDraw = [&](const MeshDraw& draw) {
        if (draw.mesh == nullptr) return;

        const vec3 worldPosition(draw.transform[3]);
        const f32 viewDepth = (view * vec4(worldPosition, 1.0f)).z;
        const bool transparent = draw.material != nullptr && draw.material->isTransparent();

        draws.push_back(draw);
        keys.push_back(MeshSortKey{transparent, viewDepth});
    };

    for (const RenderInstanceRecord& record : m_extract.staticRecords()) {
        if (record.mesh == nullptr) continue;

        addDraw(MeshDraw{record.mesh, record.material, record.transform, record.meshId,
                         record.materialId, record.group, record.kind});
    }

    // Statische Texte laufen ueber denselben persistenten Batch: gleiche
    // Instanzplaetze, gleiche Delta-Uploads, gleiche Gruppenreihenfolge.
    for (const MeshDraw& draw : m_staticTextDraws) {
        addDraw(draw);
    }

    m_staticBatch3d.clear();
    for (const std::size_t index : SortMeshIndices(keys)) {
        const MeshDraw& draw = draws[index];
        m_staticBatch3d.addInstance(*draw.mesh, draw.transform, draw.material, draw.meshId,
                                    draw.materialId, draw.group, draw.kind);
    }

    m_staticBatchValid = true;
    m_staticBatchRevision = m_extract.staticRevision();
    m_staticTextSignatureCached = m_staticTextSignature;
    m_staticBatchView = view;
    ++m_staticBatchRebuilds;
}

void RenderSystem::collectStaticText3d(scene::Scene& scene) {
    m_staticTextDraws.clear();
    m_staticTextMeshes.clear();

    scene.world.each([&](flecs::entity entity, Text3d& text, scene::Transform& transform) {
        if (!entity.has<StaticRender>()) return;
        if (!text.visible || text.text.empty() || text.size <= 0.0f || text.depth <= 0.0f ||
            !text.font) {
            return;
        }

        const std::shared_ptr<Mesh> mesh =
            m_textCache.getShared(*text.font, text.text, text.size, text.depth, text.quality);
        if (mesh == nullptr || mesh->getIndices().empty()) return;

        const Material* material = text.material.get();
        if (material == nullptr) material = DefaultTextMaterial(m_defaultTextMaterial).get();

        m_staticTextMeshes.push_back(mesh);
        m_staticTextDraws.push_back(MeshDraw{mesh.get(), material, transform.world, AssetId{},
                                             AssetId{}, m_extract.groupIndexFor(mesh.get(), material),
                                             RenderContentKind::Text});
    });

    // Signatur der statischen Textinstanzen: Mesh, Material, Transform und Anzahl.
    // Aendert sich nichts, bleibt der persistente Batch unveraendert.
    constexpr u64 kPrime = 0x9E3779B97F4A7C15ull;
    const auto mix = [](u64 hash, u64 value) { return (hash ^ value) * kPrime; };

    u64 signature = static_cast<u64>(m_staticTextDraws.size());
    for (const MeshDraw& draw : m_staticTextDraws) {
        signature = mix(signature, reinterpret_cast<u64>(draw.mesh));
        signature = mix(signature, reinterpret_cast<u64>(draw.material));
        signature = mix(signature, static_cast<u64>(draw.group));
        for (i32 column = 0; column < 4; ++column) {
            for (i32 row = 0; row < 4; ++row) {
                signature = mix(signature, std::bit_cast<u32>(draw.transform[column][row]));
            }
        }
    }
    m_staticTextSignature = signature;
}

void RenderSystem::collectText3d(scene::Scene& scene) {
    scene.world.each([&](flecs::entity entity, Text3d& text, scene::Transform& transform) {
        // Statische Texte sitzen bereits im persistenten Batch.
        if (entity.has<StaticRender>()) return;
        if (!text.visible || text.text.empty() || text.size <= 0.0f || text.depth <= 0.0f ||
            !text.font) {
            return;
        }

        const std::shared_ptr<Mesh> mesh =
            m_textCache.getShared(*text.font, text.text, text.size, text.depth, text.quality);
        if (mesh == nullptr || mesh->getIndices().empty()) return;

        const Material* material = text.material.get();
        if (material == nullptr) material = DefaultTextMaterial(m_defaultTextMaterial).get();

        // Derselbe Gruppen-Hinweis wie die ECS-Instanzen: auch der Text laeuft ueber
        // die Gruppenreihenfolge der Extraktion, nicht ueber eine eigene Sortierung.
        m_batch3d.addInstance(*mesh, transform.world, material, AssetId{}, AssetId{},
                              m_extract.groupIndexFor(mesh.get(), material),
                              RenderContentKind::Text);
    });
}

void RenderSystem::collectSprites(scene::Scene& scene) {
    struct SpriteDraw {
        const Texture2d* texture{nullptr};
        Rectangle source{};
        vec2 position{0.0f};
        Color tint{WHITE};
    };

    std::vector<SpriteDraw> draws;
    std::vector<SpriteSortKey> keys;

    scene.world.each(
        [&](flecs::entity entity, SpriteRenderer& renderer, scene::Transform& transform) {
            (void)entity;
            if (!renderer.visible || !renderer.texture) return;

            Rectangle source = renderer.source;
            if (source.width <= 0.0f || source.height <= 0.0f) {
                source = Rectangle{0.0f, 0.0f,
                                   static_cast<f32>(renderer.texture->getWidth()),
                                   static_cast<f32>(renderer.texture->getHeight())};
            }

            const vec2 position(transform.world[3][0], transform.world[3][1]);
            draws.push_back(SpriteDraw{renderer.texture.get(), source, position, renderer.tint});
            keys.push_back(SpriteSortKey{renderer.sortingOrder, position.y});
        });

    m_batch2d.clear();
    BeginBatch2d(&m_batch2d);
    for (const std::size_t index : SortSpriteIndices(keys)) {
        const SpriteDraw& draw = draws[index];
        DrawTexture(*draw.texture, draw.source, draw.position, draw.tint);
    }
    EndBatch2d();
}

void RenderSystem::collectText(scene::Scene& scene) {
    const Font* font = g_defaultFont.isValid() ? &g_defaultFont : nullptr;
    if (font == nullptr) return;

    scene.world.each(
        [&](flecs::entity entity, Text2d& text, scene::Transform& transform) {
            (void)entity;
            if (!text.visible || text.text.empty() || text.size <= 0.0f) return;

            const vec2 position(transform.world[3][0], transform.world[3][1]);
            const TextLayoutResult layout = LayoutText(*font, text.text, text.size, text.options);
            for (const TextLine& line : layout.lines) {
                DrawText(*font, line.text, position + line.offset, text.size, text.color);
            }
        });
}

std::shared_ptr<Texture2d> RenderSystem::getOrCreateTexture(const Image& image) {
    const auto found = m_textureCache.find(&image);
    if (found != m_textureCache.end()) return found->second;

    auto texture = std::make_shared<Texture2d>(Texture2d::FromImage(image));
    m_textureCache.emplace(&image, texture);
    return texture;
}

void RenderSystem::onRender(scene::Scene& scene, FrameGraph& graph, flecs::world* stage) {
    scene.updateTransforms();
    m_static2d.build();

    // Die Einstellungen des Frames sind die Basis: Kamera und Lichter kommen aus
    // der Szene dazu, Pool- und Pfad-Einstellungen des Aufrufers bleiben erhalten.
    m_settings = graph.getSettings();

    collectCameras(scene, graph.getViewport());
    collectLights(scene);
    collectMeshes(scene, stage);
    collectSprites(scene);
    // Text landet im gleichen 2D-Batch, nach den Sprites, ohne sie zu loeschen.
    AppendBatch2d(&m_batch2d);
    collectText(scene);
    EndBatch2d();

    graph.setSettings(m_settings);
    if (!m_staticBatch3d.isEmpty()) graph.submit3d(m_staticBatch3d);
    if (!m_batch3d.isEmpty()) graph.submit3d(m_batch3d);
    if (!m_static2d.batch().isEmpty()) graph.submit2d(m_static2d.batch(), m_view2d);
    if (!m_batch2d.isEmpty()) graph.submit2d(m_batch2d, m_view2d);
}

std::shared_ptr<RenderSystem> RegisterRenderSystem(flecs::world& world, scene::Scene& scene,
                                                   FrameGraph& graph,
                                                   std::shared_ptr<RenderSystem> system) {
    if (!system) system = std::make_shared<RenderSystem>();

    // Komponenten und Observer jetzt registrieren, nicht erst beim ersten
    // onExtract() im laufenden Render-System: flecs darf waehrend eines
    // Systemlaufs keine Components anlegen.
    system->extractSystem().prepare(scene);

    world.system("RenderSystem")
        .kind(scene.renderPhase())
        .run([system, &scene, &graph](flecs::iter& it) {
            // Struktur-Aenderungen (z.B. RenderDirty entfernen) muessen ueber
            // die Stage des Systems laufen; die Haupt-World ist waehrend des
            // Systemlaufs readonly.
            flecs::world stage = it.stage();
            system->onRender(scene, graph, &stage);
        });
    return system;
}

}  // namespace sgl::engine
