#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · ModelArena
//
// Eine monotone PMR-Arena pro Modell-Load. Model/Mesh koennen ihre Puffer aus
// dieser Arena beziehen; der Speicher wird beim Zerstoeren gesammelt frei.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstddef>
#include <memory_resource>

namespace sgl {

class ModelArena {
public:
    explicit ModelArena(std::size_t initialBytes = 1u << 20) : m_resource(initialBytes) {}

    ModelArena(const ModelArena&) = delete;
    ModelArena& operator=(const ModelArena&) = delete;

    [[nodiscard]] std::pmr::memory_resource* resource() noexcept { return &m_resource; }
    [[nodiscard]] const std::pmr::memory_resource* resource() const noexcept {
        return &m_resource;
    }

private:
    std::pmr::monotonic_buffer_resource m_resource;
};

}  // namespace sgl
