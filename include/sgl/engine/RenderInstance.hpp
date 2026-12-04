#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · RenderInstance / InstanceBuffer / DrawGroups
//
// CPU-seitige Instanzdaten fuer die ECS-Extraktion. Sie enthalten keine
// GL-Handles. Der Renderer spaeter nur diese kompakten Records und Gruppen
// hochladen.
// ─────────────────────────────────────────────────────────────────────────────

#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

#include "sgl/AssetRegistry.hpp"
#include "sgl/RenderContent.hpp"
#include "sgl/Types.hpp"

namespace sgl {
class Mesh;
class Material;
}  // namespace sgl

namespace sgl::engine {

inline constexpr u32 kInvalidRenderSlot = 0xFFFFFFFFu;

// Gruppen-Hinweis einer Instanz. Er identifiziert die Draw-Gruppe, in der die
// Extraktion die Instanz gesammelt hat, und ist der Sortierschluessel des
// Renderers. Der Wert entspricht sgl::kNoDrawGroup3d.
inline constexpr u32 kNoDrawGroup = 0xFFFFFFFFu;

// Schluessel einer Draw-Gruppe: Mesh und Material. Rein CPU-seitig.
struct DrawGroupKey {
    const Mesh*     mesh{nullptr};
    const Material* material{nullptr};

    bool operator==(const DrawGroupKey&) const = default;
};

struct DrawGroupKeyHash {
    std::size_t operator()(const DrawGroupKey& key) const {
        u64 mixed = static_cast<u64>(reinterpret_cast<std::uintptr_t>(key.mesh)) * 1099511628211ull;
        mixed = (mixed ^ static_cast<u64>(reinterpret_cast<std::uintptr_t>(key.material))) *
                1099511628211ull;
        return static_cast<std::size_t>(mixed);
    }
};

// ECS-Komponente: stabiler Slot fuer spaetere GPU-Instanzdaten.
struct RenderInstance {
    u32 slot{kInvalidRenderSlot};
};

struct RenderInstanceRecord {
    mat4 transform{1.0f};
    const Mesh* mesh{nullptr};
    const Material* material{nullptr};
    AssetId meshId{};
    AssetId materialId{};
    u32 flags{0};
    u32 slot{kInvalidRenderSlot};

    // Draw-Gruppe dieser Instanz (siehe kNoDrawGroup). Der Renderer uebernimmt
    // diese Gruppenzuordnung direkt, statt erneut nach Objektadresse zu sortieren.
    u32 group{kNoDrawGroup};

    // Inhalt der Instanz: Primitive, Form, Mesh-Asset oder Text.
    RenderContentKind kind{RenderContentKind::Unknown};
};

struct DrawGroup {
    const Mesh* mesh{nullptr};
    const Material* material{nullptr};
    AssetId meshId{};
    AssetId materialId{};
    u32 firstInstance{0};
    u32 instanceCount{0};

    // Gruppen-Hinweis, mit dem diese Gruppe im Renderer wieder zu finden ist.
    u32 group{kNoDrawGroup};

    // Inhalt der Gruppe, uebernommen von der ersten Instanz.
    RenderContentKind kind{RenderContentKind::Unknown};
};

class InstanceBuffer {
public:
    void beginFrame() noexcept { m_records.clear(); }

    void add(RenderInstanceRecord record) { m_records.push_back(std::move(record)); }

    [[nodiscard]] const std::vector<RenderInstanceRecord>& records() const noexcept {
        return m_records;
    }
    [[nodiscard]] std::vector<RenderInstanceRecord>& records() noexcept { return m_records; }
    [[nodiscard]] std::size_t size() const noexcept { return m_records.size(); }
    [[nodiscard]] bool empty() const noexcept { return m_records.empty(); }

private:
    std::vector<RenderInstanceRecord> m_records;
};

// Sortiert Instanzen stabil nach Mesh und Material und liefert kompakte Gruppen.
[[nodiscard]] inline std::vector<DrawGroup> BuildDrawGroups(std::span<RenderInstanceRecord> records) {
    std::stable_sort(records.begin(), records.end(), [](const RenderInstanceRecord& a,
                                                        const RenderInstanceRecord& b) {
        if (a.mesh != b.mesh) return std::less<const Mesh*>{}(a.mesh, b.mesh);
        if (a.material != b.material) return std::less<const Material*>{}(a.material, b.material);
        return a.slot < b.slot;
    });

    std::vector<DrawGroup> groups;
    std::size_t index = 0;
    while (index < records.size()) {
        const RenderInstanceRecord& first = records[index];
        std::size_t end = index + 1;

        while (end < records.size() && records[end].mesh == first.mesh &&
               records[end].material == first.material) {
            ++end;
        }

        groups.push_back(DrawGroup{
            first.mesh,
            first.material,
            first.meshId,
            first.materialId,
            static_cast<u32>(index),
            static_cast<u32>(end - index),
            first.group,
            first.kind,
        });
        index = end;
    }

    return groups;
}

class RenderSlotAllocator {
public:
    [[nodiscard]] u32 allocate() {
        u32 slot = 0;
        if (!m_freeList.empty()) {
            slot = m_freeList.back();
            m_freeList.pop_back();
        } else {
            slot = m_nextSlot++;
            if (m_used.size() <= slot) m_used.resize(static_cast<std::size_t>(slot) + 1u, false);
        }

        m_used[slot] = true;
        ++m_allocated;
        return slot;
    }

    void free(u32 slot) {
        if (slot >= m_used.size() || !m_used[slot]) return;
        m_used[slot] = false;
        m_freeList.push_back(slot);
        --m_allocated;
    }

    [[nodiscard]] bool isAllocated(u32 slot) const noexcept {
        return slot < m_used.size() && m_used[slot];
    }

    [[nodiscard]] std::size_t allocatedCount() const noexcept { return m_allocated; }
    [[nodiscard]] std::size_t freeCount() const noexcept { return m_freeList.size(); }
    [[nodiscard]] u32 highWatermark() const noexcept { return m_nextSlot; }

private:
    std::vector<u32> m_freeList;
    std::vector<bool> m_used;
    std::size_t m_allocated{0};
    u32 m_nextSlot{0};
};

}  // namespace sgl::engine
