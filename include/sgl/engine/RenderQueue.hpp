#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · RenderQueue
//
// Gemeinsame, duenne Sicht auf Batch2d und Batch3d. Systeme koennen damit
// generisch gegen eine Queue programmieren (clear/isEmpty/count), ohne die
// konkreten Batch-Typen zu kennen.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstddef>

#include "sgl/Render2d.hpp"
#include "sgl/Render3d.hpp"

namespace sgl::engine {

struct RenderQueueStats {
    std::size_t count{0};
};

template <class Batch>
struct RenderQueueTraits;

template <>
struct RenderQueueTraits<Batch2d> {
    static std::size_t count(const Batch2d& batch) noexcept { return batch.getCommandCount(); }
};

template <>
struct RenderQueueTraits<Batch3d> {
    static std::size_t count(const Batch3d& batch) noexcept { return batch.getInstanceCount(); }
};

template <class Batch>
class RenderQueueView {
public:
    explicit RenderQueueView(Batch& batch) noexcept : m_batch(&batch) {}

    void clear() { m_batch->clear(); }

    [[nodiscard]] bool isEmpty() const noexcept { return m_batch->isEmpty(); }
    [[nodiscard]] std::size_t getCount() const noexcept {
        return RenderQueueTraits<Batch>::count(*m_batch);
    }
    [[nodiscard]] RenderQueueStats getStats() const noexcept {
        return RenderQueueStats{getCount()};
    }

    [[nodiscard]] Batch& getBatch() const noexcept { return *m_batch; }

private:
    Batch* m_batch{nullptr};
};

using RenderQueue2d = RenderQueueView<Batch2d>;
using RenderQueue3d = RenderQueueView<Batch3d>;

}  // namespace sgl::engine
