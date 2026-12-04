#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · AssetRegistry
//
// Stabile Asset-Handles fuer Meshes, Materialien, Texturen, Fonts und spaetere
// GPU-Caches. Die Registry besitzt keine GPU-Ressourcen und keine Assets selbst;
// sie vergibt nur kopierbare IDs mit Generation, damit entfernte Handles sicher
// als ungültig erkannt werden.
//
// Beispiel:
//
//   AssetRegistry assets;
//   AssetId mesh = assets.add("models/level.glb");
//   if (assets.contains(mesh)) {
//       std::cout << assets.name(mesh);
//   }
//   assets.remove(mesh);
// ─────────────────────────────────────────────────────────────────────────────

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "sgl/Types.hpp"

namespace sgl {

struct AssetId {
    u32 index{0};
    u32 generation{0};

    [[nodiscard]] bool isValid() const noexcept { return generation != 0u; }
    bool operator==(const AssetId&) const noexcept = default;
};

struct InvalidAssetId {};

// Hash fuer AssetIds, damit Caches nach der stabilen ID statt nach einem
// Objektzeiger suchen koennen.
struct AssetIdHash {
    std::size_t operator()(const AssetId& id) const noexcept {
        const u64 mixed = (static_cast<u64>(id.index) << 32u) | static_cast<u64>(id.generation);
        return static_cast<std::size_t>(mixed * 0x9E3779B97F4A7C15ull);
    }
};

template <typename T>
struct AssetHandle {
    AssetId id{};

    [[nodiscard]] bool isValid() const noexcept { return id.isValid(); }
    bool operator==(const AssetHandle<T>&) const noexcept = default;
};

class AssetRegistry {
public:
    [[nodiscard]] AssetId add(std::string name) {
        u32 index = 0;
        if (!m_freeIndices.empty()) {
            index = m_freeIndices.back();
            m_freeIndices.pop_back();
        } else {
            index = static_cast<u32>(m_slots.size());
            m_slots.push_back(Slot{});
        }

        Slot& slot = m_slots[index];
        slot.name = std::move(name);
        slot.used = true;
        if (slot.generation == 0u) slot.generation = 1u;
        ++m_count;
        return AssetId{index, slot.generation};
    }

    [[nodiscard]] bool contains(AssetId id) const noexcept {
        return id.isValid() && id.index < m_slots.size() && m_slots[id.index].used &&
               m_slots[id.index].generation == id.generation;
    }

    [[nodiscard]] bool remove(AssetId id) {
        if (!contains(id)) return false;

        Slot& slot = m_slots[id.index];
        slot.used = false;
        slot.name.clear();
        ++slot.generation;
        if (slot.generation == 0u) ++slot.generation;
        m_freeIndices.push_back(id.index);
        --m_count;
        return true;
    }

    [[nodiscard]] std::string_view name(AssetId id) const {
        if (!contains(id)) return {};
        return m_slots[id.index].name;
    }

    [[nodiscard]] std::size_t size() const noexcept { return m_count; }
    [[nodiscard]] std::size_t capacity() const noexcept { return m_slots.size(); }

    void clear() {
        for (Slot& slot : m_slots) {
            if (slot.used) {
                slot.used = false;
                slot.name.clear();
                ++slot.generation;
                if (slot.generation == 0u) ++slot.generation;
            }
        }
        m_freeIndices.clear();
        m_count = 0;
    }

private:
    struct Slot {
        std::string name;
        u32 generation{0};
        bool used{false};
    };

    std::vector<Slot> m_slots;
    std::vector<u32> m_freeIndices;
    std::size_t m_count{0};
};

}  // namespace sgl
