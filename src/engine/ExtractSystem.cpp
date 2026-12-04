#include <sgl/engine/ExtractSystem.hpp>

#include <algorithm>
#include <string>
#include <vector>

namespace sgl::engine {
namespace {

static_assert(kNoDrawGroup == kNoDrawGroup3d,
              "Der Gruppen-Sentinel muss in Extraktion und Renderer identisch sein");

u32 NextExtractSystemId() {
    static u32 nextId = 0u;
    return ++nextId;
}

void EnsureRenderInstance(flecs::entity entity) {
    if (!entity.has<RenderInstance>()) {
        entity.add<RenderInstance>();
    }
}

}  // namespace

ExtractSystem::ExtractSystem() : m_id(NextExtractSystemId()), m_slots(std::make_shared<RenderSlotAllocator>()) {}

void ExtractSystem::ensureObservers(scene::Scene& scene) {
    if (m_observersRegistered) return;

    flecs::world& world = scene.world;
    world.component<StaticRender>();
    world.component<DynamicRender>();
    world.component<RenderDirty>();
    world.component<RenderInstance>();
    world.component<PrimitiveRenderer>();
    world.component<ShapeRenderer>();
    // Diese Komponenten werden vom RenderSystem gelesen. Sie muessen ebenfalls
    // vor dem ersten Systemlauf registriert sein, sonst legt flecs sie beim
    // ersten Query mitten in der Pipeline an und bricht ab.
    world.component<MeshRenderer>();
    world.component<SpriteRenderer>();
    world.component<Camera>();
    world.component<Light>();
    world.component<Text2d>();
    world.component<Text3d>();

    const std::string suffix = "_" + std::to_string(m_id);

    world.observer<scene::Transform>(("TransformRenderDirty" + suffix).c_str())
        .with<MeshRenderer>()
        .event(flecs::OnSet)
        .each([](flecs::entity entity, scene::Transform&) {
            entity.add<RenderDirty>();
        });

    world.observer<scene::Transform>(("TransformPrimitiveDirty" + suffix).c_str())
        .with<PrimitiveRenderer>()
        .event(flecs::OnSet)
        .each([](flecs::entity entity, scene::Transform&) {
            entity.add<RenderDirty>();
        });

    world.observer<MeshRenderer>(("MeshRendererRenderDirty" + suffix).c_str())
        .event(flecs::OnSet)
        .each([](flecs::entity entity, MeshRenderer&) {
            entity.add<RenderDirty>();
        });

    world.observer<PrimitiveRenderer>(("PrimitiveRendererRenderDirty" + suffix).c_str())
        .event(flecs::OnSet)
        .each([](flecs::entity entity, PrimitiveRenderer&) {
            entity.add<RenderDirty>();
        });

    world.observer<ShapeRenderer>(("ShapeRendererRenderDirty" + suffix).c_str())
        .event(flecs::OnSet)
        .each([](flecs::entity entity, ShapeRenderer&) {
            entity.add<RenderDirty>();
        });

    world.observer<scene::Transform>(("TransformShapeDirty" + suffix).c_str())
        .with<ShapeRenderer>()
        .event(flecs::OnSet)
        .each([](flecs::entity entity, scene::Transform&) {
            entity.add<RenderDirty>();
        });

    // RenderInstance sofort beim Hinzufuegen des Renderers anlegen. Das
    // passiert ausserhalb des Render-Systems; onExtract() darf waehrend eines
    // laufenden Systems keine Components mehr hinzufuegen (flecs ist dann
    // readonly).
    world.observer<MeshRenderer>(("MeshRendererOnAdd" + suffix).c_str())
        .event(flecs::OnAdd)
        .each([](flecs::entity entity, MeshRenderer&) { EnsureRenderInstance(entity); });

    world.observer<PrimitiveRenderer>(("PrimitiveRendererOnAdd" + suffix).c_str())
        .event(flecs::OnAdd)
        .each([](flecs::entity entity, PrimitiveRenderer&) { EnsureRenderInstance(entity); });

    world.observer<ShapeRenderer>(("ShapeRendererOnAdd" + suffix).c_str())
        .event(flecs::OnAdd)
        .each([](flecs::entity entity, ShapeRenderer&) { EnsureRenderInstance(entity); });

    std::shared_ptr<RenderSlotAllocator> slots = m_slots;

    world.observer<RenderInstance>(("RenderInstanceOnAdd" + suffix).c_str())
        .event(flecs::OnAdd)
        .each([slots](flecs::entity entity, RenderInstance& instance) {
            (void)entity;
            if (instance.slot == kInvalidRenderSlot) {
                instance.slot = slots->allocate();
            }
        });

    world.observer<RenderInstance>(("RenderInstanceOnRemove" + suffix).c_str())
        .event(flecs::OnRemove)
        .each([slots](flecs::entity entity, RenderInstance& instance) {
            (void)entity;
            if (instance.slot != kInvalidRenderSlot) {
                slots->free(instance.slot);
            }
        });

    m_observersRegistered = true;
}

void ExtractSystem::ensureSlots(scene::Scene& scene, const bool addMissing) {
    std::vector<flecs::entity> missing;
    std::vector<flecs::entity> invalid;

    const auto check = [&](flecs::entity entity) {
        const RenderInstance* instance = entity.try_get<RenderInstance>();
        if (instance == nullptr) {
            if (addMissing) missing.push_back(entity);
        } else if (instance->slot == kInvalidRenderSlot) {
            invalid.push_back(entity);
        }
    };

    scene.world.each(
        [&](flecs::entity entity, MeshRenderer& renderer, scene::Transform& transform) {
            (void)renderer;
            (void)transform;
            check(entity);
        });

    scene.world.each(
        [&](flecs::entity entity, PrimitiveRenderer& renderer, scene::Transform& transform) {
            (void)renderer;
            (void)transform;
            check(entity);
        });

    scene.world.each(
        [&](flecs::entity entity, ShapeRenderer& renderer, scene::Transform& transform) {
            (void)renderer;
            (void)transform;
            check(entity);
        });

    for (flecs::entity entity : missing) {
        entity.add<RenderInstance>();
    }

    for (flecs::entity entity : invalid) {
        RenderInstance* instance = entity.try_get_mut<RenderInstance>();
        if (instance != nullptr && instance->slot == kInvalidRenderSlot) {
            instance->slot = m_slots->allocate();
        }
    }
}

AssetId ExtractSystem::registerMesh(const Mesh* mesh) {
    if (mesh == nullptr) return {};

    const auto found = m_meshIds.find(mesh);
    if (found != m_meshIds.end() && m_assets.contains(found->second)) return found->second;

    const std::string name = mesh->getName().empty() ? "mesh" : mesh->getName();
    const AssetId id = m_assets.add(name + "#" + std::to_string(m_assets.capacity() + 1u));
    m_meshIds.insert_or_assign(mesh, id);
    return id;
}

AssetId ExtractSystem::registerMaterial(const Material* material) {
    if (material == nullptr) return {};

    const auto found = m_materialIds.find(material);
    if (found != m_materialIds.end() && m_assets.contains(found->second)) return found->second;

    const AssetId id = m_assets.add("material#" + std::to_string(m_assets.capacity() + 1u));
    m_materialIds.insert_or_assign(material, id);
    return id;
}

RenderInstanceRecord ExtractSystem::makeRecord(flecs::entity entity, const MeshRenderer& renderer,
                                               const scene::Transform& transform) {
    RenderInstanceRecord record;
    record.transform = transform.world;
    record.mesh = renderer.mesh.get();

    if (renderer.material) {
        record.material = renderer.material.get();
    } else if (renderer.mesh) {
        record.material = renderer.mesh->getMaterial().get();
    }

    record.meshId = registerMesh(record.mesh);
    record.materialId = registerMaterial(record.material);
    record.group = groupIndexFor(record.mesh, record.material);
    record.kind = RenderContentKind::MeshAsset;

    const RenderInstance* instance = entity.try_get<RenderInstance>();
    if (instance != nullptr) {
        record.slot = instance->slot;
    }

    return record;
}

RenderInstanceRecord ExtractSystem::makePrimitiveRecord(flecs::entity entity,
                                                        const PrimitiveRenderer& renderer,
                                                        const scene::Transform& transform) {
    RenderInstanceRecord record;
    record.transform = transform.world;
    record.mesh = &GetPrimitiveMesh3d(renderer.kind, renderer.arg0, renderer.arg1);

    if (renderer.material) {
        record.material = renderer.material.get();
    } else if (record.mesh != nullptr) {
        record.material = record.mesh->getMaterial().get();
    }

    record.meshId = registerMesh(record.mesh);
    record.materialId = registerMaterial(record.material);
    record.group = groupIndexFor(record.mesh, record.material);
    record.kind = RenderContentKind::Primitive;

    const RenderInstance* instance = entity.try_get<RenderInstance>();
    if (instance != nullptr) {
        record.slot = instance->slot;
    }

    return record;
}

RenderInstanceRecord ExtractSystem::makeShapeRecord(flecs::entity entity,
                                                    const ShapeRenderer& renderer,
                                                    const scene::Transform& transform) {
    RenderInstanceRecord record;
    record.transform = transform.world;

    const std::shared_ptr<Mesh> mesh = m_shapeCache.getShared(renderer.shape);
    if (mesh == nullptr || mesh->getIndices().empty()) return record;

    record.mesh = mesh.get();

    if (renderer.material) {
        record.material = renderer.material.get();
    } else {
        record.material = mesh->getMaterial().get();
    }

    // Kachelebenen sind texturierte Flaechen, duenne Linien und Splinezuege sind
    // Linienlisten: beides entscheidet mit, wie der Renderer die Gruppe zeichnet.
    const bool lineTopology = (renderer.shape.kind == ShapeKind3d::Line ||
                               renderer.shape.kind == ShapeKind3d::Polyline ||
                               (renderer.shape.kind == ShapeKind3d::Spline &&
                                renderer.shape.stroked)) &&
                              renderer.shape.style.width <= 1.0f;

    record.meshId = registerMesh(record.mesh);
    record.materialId = registerMaterial(record.material);
    record.group = groupIndexFor(record.mesh, record.material);
    if (renderer.shape.kind == ShapeKind3d::Tilemap) {
        record.kind = RenderContentKind::Textured;
    } else if (lineTopology) {
        record.kind = RenderContentKind::Line;
    } else {
        record.kind = RenderContentKind::Shape;
    }

    const RenderInstance* instance = entity.try_get<RenderInstance>();
    if (instance != nullptr) {
        record.slot = instance->slot;
    }

    return record;
}

void ExtractSystem::rebuildStatic(scene::Scene& scene) {
    m_staticRecords.clear();

    scene.world.each(
        [&](flecs::entity entity, MeshRenderer& renderer, scene::Transform& transform) {
            if (!entity.has<StaticRender>()) return;
            if (!renderer.visible || !renderer.mesh) return;

            m_staticRecords.push_back(makeRecord(entity, renderer, transform));
        });

    scene.world.each(
        [&](flecs::entity entity, PrimitiveRenderer& renderer, scene::Transform& transform) {
            if (!entity.has<StaticRender>()) return;
            if (!renderer.visible) return;

            m_staticRecords.push_back(makePrimitiveRecord(entity, renderer, transform));
        });

    scene.world.each(
        [&](flecs::entity entity, ShapeRenderer& renderer, scene::Transform& transform) {
            if (!entity.has<StaticRender>()) return;
            if (!renderer.visible) return;

            m_staticRecords.push_back(makeShapeRecord(entity, renderer, transform));
        });

    m_staticEntityCount = scene.world.query<MeshRenderer, StaticRender>().count() +
                          scene.world.query<PrimitiveRenderer, StaticRender>().count() +
                          scene.world.query<ShapeRenderer, StaticRender>().count();

    // Statische Records nach Slot sortieren: die Reihenfolge ist damit unabhaengig
    // davon, in welcher Archetyp-Reihenfolge flecs die Entities ablaeuft. Sie bleibt
    // auch nach RenderDirty gleich, sodass der Renderer nur die betroffene Instanz
    // nachladen muss, statt den gesamten Instanzblock neu hochzuladen.
    std::ranges::sort(m_staticRecords, [](const RenderInstanceRecord& a, const RenderInstanceRecord& b) {
        return a.slot < b.slot;
    });

    m_staticValid = true;
    ++m_staticRevision;
}

void ExtractSystem::clearDirty(scene::Scene& scene, flecs::world* stage) {
    if (scene.world.query<RenderDirty>().count() == 0) return;

    std::vector<flecs::entity> dirtyEntities;
    scene.world.each([&dirtyEntities](flecs::entity entity) {
        if (entity.has<RenderDirty>()) dirtyEntities.push_back(entity);
    });

    for (flecs::entity entity : dirtyEntities) {
        if (stage != nullptr) {
            // Waehrend eines Systemlaufs ist die Haupt-World readonly.
            // Struktur-Aenderungen muessen ueber die Stage laufen und werden
            // nach dem System zusammengefuehrt.
            stage->entity(entity.id()).remove<RenderDirty>();
        } else {
            entity.remove<RenderDirty>();
        }
    }
}

void ExtractSystem::prepare(scene::Scene& scene) {
    ensureObservers(scene);
    ensureSlots(scene, true);
}

void ExtractSystem::onExtract(scene::Scene& scene, flecs::world* stage) {
    ensureObservers(scene);
    // Direkte Aufrufe ausserhalb eines Systems duerfen fehlende Slots anlegen.
    // Im Render-System (stage != nullptr) ist die World readonly; dort kommen
    // die Slots aus den OnAdd-Observern bzw. aus prepare().
    ensureSlots(scene, stage == nullptr);
    const bool dirtyStatic = scene.world.query<RenderDirty, StaticRender>().count() > 0;
    const std::size_t staticCount = scene.world.query<MeshRenderer, StaticRender>().count() +
                                    scene.world.query<PrimitiveRenderer, StaticRender>().count() +
                                    scene.world.query<ShapeRenderer, StaticRender>().count();
    if (!m_staticValid || dirtyStatic || staticCount != m_staticEntityCount) {
        rebuildStatic(scene);
    }

    m_dynamic.beginFrame();
    scene.world.each(
        [&](flecs::entity entity, MeshRenderer& renderer, scene::Transform& transform) {
            if (entity.has<StaticRender>()) return;
            if (!renderer.visible || !renderer.mesh) return;

            m_dynamic.add(makeRecord(entity, renderer, transform));
        });

    scene.world.each(
        [&](flecs::entity entity, PrimitiveRenderer& renderer, scene::Transform& transform) {
            if (entity.has<StaticRender>()) return;
            if (!renderer.visible) return;

            m_dynamic.add(makePrimitiveRecord(entity, renderer, transform));
        });

    scene.world.each(
        [&](flecs::entity entity, ShapeRenderer& renderer, scene::Transform& transform) {
            if (entity.has<StaticRender>()) return;
            if (!renderer.visible) return;

            m_dynamic.add(makeShapeRecord(entity, renderer, transform));
        });

    assignGroupIndices();

    std::vector<RenderInstanceRecord> all;
    all.reserve(m_staticRecords.size() + m_dynamic.size());
    all.insert(all.end(), m_staticRecords.begin(), m_staticRecords.end());
    all.insert(all.end(), m_dynamic.records().begin(), m_dynamic.records().end());
    m_groups = BuildDrawGroups(all);

    pruneGroupIndices();
    clearDirty(scene, stage);
}

u32 ExtractSystem::groupIndexFor(const Mesh* mesh, const Material* material) {
    if (mesh == nullptr) return kNoDrawGroup;

    const DrawGroupKey key{mesh, material};
    const auto found = m_groupIndices.find(key);
    if (found != m_groupIndices.end()) {
        found->second.lastSeen = m_groupFrame;
        return found->second.index;
    }

    const u32 index = m_nextGroupIndex++;
    m_groupIndices.emplace(key, GroupEntry{index, m_groupFrame});
    return index;
}

// Jeder Record bekommt den Hinweis seiner Draw-Gruppe. Aendert sich der Hinweis
// einer statischen Instanz, steigt die statische Revision: der Renderer baut dann
// seinen persistenten Batch neu, weil sich die Gruppenzuordnung geaendert hat.
void ExtractSystem::assignGroupIndices() {
    ++m_groupFrame;

    for (RenderInstanceRecord& record : m_staticRecords) {
        const u32 group = groupIndexFor(record.mesh, record.material);
        if (record.group != group) {
            record.group = group;
            ++m_staticRevision;
        }
    }

    for (RenderInstanceRecord& record : m_dynamic.records()) {
        record.group = groupIndexFor(record.mesh, record.material);
    }
}

// Hinweise, die seit zwei Frames nicht mehr benutzt wurden, fallen weg. Eine
// wiederkehrende Kombination erhaelt dann eine neue Nummer; das betrifft nur
// dynamische Instanzen, statische Gruppen sind in jedem Frame vertreten.
void ExtractSystem::pruneGroupIndices() {
    for (auto entry = m_groupIndices.begin(); entry != m_groupIndices.end();) {
        if (entry->second.lastSeen + 1u < m_groupFrame) {
            entry = m_groupIndices.erase(entry);
        } else {
            ++entry;
        }
    }
}

}  // namespace sgl::engine
