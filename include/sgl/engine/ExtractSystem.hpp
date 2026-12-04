#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · ExtractSystem
//
// Uebersetzt ECS-Renderer-Komponenten in kompakte CPU-Instanzdaten und
// Draw-Gruppen. Es enthaelt keine GL-Handles und keine Fensterreferenzen.
// Statische Instanzen werden nur bei Dirty-Markierung oder Strukturanderung
// neu aufgebaut; dynamische Instanzen werden pro Frame extrahiert.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstddef>
#include <memory>
#include <unordered_map>
#include <vector>

#include <flecs.h>

#include "sgl/engine/RenderComponents.hpp"
#include "sgl/engine/RenderInstance.hpp"
#include "sgl/scene/Scene.hpp"

namespace sgl::engine {

class ExtractSystem {
public:
    ExtractSystem();

    // Muss einmalig vor dem ersten Systemlauf aufgerufen werden. Registriert
    // Komponenten und Observer und weist vorhandenen Render-Entities ihren Slot
    // zu. flecs erlaubt keine Component-Registrierung waehrend eines laufenden
    // Systems; ohne diesen Aufruf wuerde der erste onExtract() abbrechen.
    void prepare(scene::Scene& scene);

    void onExtract(scene::Scene& scene, flecs::world* stage = nullptr);

    [[nodiscard]] const std::vector<RenderInstanceRecord>& staticRecords() const noexcept {
        return m_staticRecords;
    }
    [[nodiscard]] const InstanceBuffer& dynamicBuffer() const noexcept { return m_dynamic; }
    [[nodiscard]] const std::vector<DrawGroup>& drawGroups() const noexcept { return m_groups; }

    [[nodiscard]] RenderSlotAllocator& slotAllocator() noexcept { return *m_slots; }
    [[nodiscard]] const RenderSlotAllocator& slotAllocator() const noexcept { return *m_slots; }

    [[nodiscard]] std::size_t staticCount() const noexcept { return m_staticRecords.size(); }
    // Anzahl der statischen Render-Entities, die die letzte Extraktion gesehen hat.
    [[nodiscard]] std::size_t staticEntityCount() const noexcept { return m_staticEntityCount; }
    [[nodiscard]] std::size_t dynamicCount() const noexcept { return m_dynamic.size(); }
    [[nodiscard]] std::size_t groupCount() const noexcept { return m_groups.size(); }

    // Steigt nur, wenn die statischen Records tatsaechlich neu aufgebaut wurden.
    // Der Renderer nutzt die Revision, um persistente GPU-/Batch-Daten zu halten.
    [[nodiscard]] u64 staticRevision() const noexcept { return m_staticRevision; }

    // Stabile AssetIds fuer die Meshes/Materialien der letzten Extraktion. Die
    // Registry besitzt keine Assets und keine GPU-Ressourcen, sie vergibt nur IDs
    // mit Generation.
    [[nodiscard]] const AssetRegistry& assetRegistry() const noexcept { return m_assets; }
    [[nodiscard]] std::size_t meshAssetCount() const noexcept { return m_meshIds.size(); }
    [[nodiscard]] std::size_t materialAssetCount() const noexcept { return m_materialIds.size(); }

    // Anzahl unterschiedlicher Formen im Mesh-Cache der ShapeRenderer-Komponenten.
    [[nodiscard]] std::size_t shapeMeshCacheSize() const noexcept { return m_shapeCache.size(); }

    // Gruppen-Hinweis einer Mesh-/Material-Kombination. Der Hinweis ist stabil,
    // solange beide Objekte dieselben bleiben: eine neue Gruppe bekommt eine neue
    // Nummer, eine bestehende Gruppe behaelt ihre. Damit verschieben sich die
    // Hinweise der statischen Szene nicht, wenn eine dynamische Gruppe hinzukommt.
    // Auch Instanzen ausserhalb der Extraktion (zum Beispiel 3D-Text) nutzen
    // denselben Hinweis.
    [[nodiscard]] u32 groupIndexFor(const Mesh* mesh, const Material* material);

    // Anzahl verschiedener Gruppen-Hinweise, die gerade in Verwendung stehen.
    [[nodiscard]] std::size_t groupHintCount() const noexcept { return m_groupIndices.size(); }

private:
    void ensureObservers(scene::Scene& scene);
    void ensureSlots(scene::Scene& scene, bool addMissing);
    void rebuildStatic(scene::Scene& scene);
    void clearDirty(scene::Scene& scene, flecs::world* stage);
    void assignGroupIndices();
    void pruneGroupIndices();

    [[nodiscard]] AssetId registerMesh(const Mesh* mesh);
    [[nodiscard]] AssetId registerMaterial(const Material* material);

    [[nodiscard]] RenderInstanceRecord makeRecord(flecs::entity entity,
                                                  const MeshRenderer& renderer,
                                                  const scene::Transform& transform);
    [[nodiscard]] RenderInstanceRecord makePrimitiveRecord(flecs::entity entity,
                                                           const PrimitiveRenderer& renderer,
                                                           const scene::Transform& transform);
    [[nodiscard]] RenderInstanceRecord makeShapeRecord(flecs::entity entity,
                                                       const ShapeRenderer& renderer,
                                                       const scene::Transform& transform);

    u32 m_id{0};
    bool m_observersRegistered{false};
    bool m_staticValid{false};
    u64  m_staticRevision{0};
    std::size_t m_staticEntityCount{0};

    InstanceBuffer m_dynamic;
    std::vector<RenderInstanceRecord> m_staticRecords;
    std::vector<DrawGroup> m_groups;
    std::shared_ptr<RenderSlotAllocator> m_slots;
    AssetRegistry m_assets;
    std::unordered_map<const Mesh*, AssetId> m_meshIds;
    std::unordered_map<const Material*, AssetId> m_materialIds;

    // CPU-Cache fuer die Meshes der ShapeRenderer-Komponenten. Er haelt die Meshes
    // ueber Frames hinweg, damit identische Formen nur einmal tesselliert werden
    // und ihre Pool-Range stabil bleibt.
    ShapeMeshCache3d m_shapeCache;

    // Gruppen-Registry: Mesh und Material bekommen eine Nummer, die stabil bleibt,
    // solange die Kombination benutzt wird. Der Renderer sortiert nach dieser Nummer
    // und uebernimmt damit die Gruppierung der Extraktion.
    struct GroupEntry {
        u32 index{0};
        u64 lastSeen{0};
    };

    std::unordered_map<DrawGroupKey, GroupEntry, DrawGroupKeyHash> m_groupIndices;
    u32 m_nextGroupIndex{0};
    u64 m_groupFrame{0};
};

}  // namespace sgl::engine
