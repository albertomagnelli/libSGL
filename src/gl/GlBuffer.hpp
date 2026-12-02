#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · GlBuffer (intern)
//
// Persistently gemappter Ring-Puffer fuer dynamische Uploads. Drei Slots
// reichen, damit die GPU lesen kann, waehrend der naechste Frame schreibt.
// Faellt automatisch auf glNamedBufferSubData zurueck, wenn das Mapping
// fehlschlaegt.
// ─────────────────────────────────────────────────────────────────────────────

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>

#include <sgl/GL.hpp>

namespace sgl::glbuffer {

using namespace ::gl;

class RingBuffer {
public:
    struct Slot {
        u32         buffer{0};
        void*       mapped{nullptr};
        std::size_t capacity{0};
        std::size_t index{0};
        GLsync      fence{nullptr};
    };

    RingBuffer() = default;

    RingBuffer(const RingBuffer&) = delete;
    RingBuffer& operator=(const RingBuffer&) = delete;

    [[nodiscard]] Slot& acquire(const std::size_t required) {
        const std::size_t index = m_next;
        Slot& slot = m_slots[index];
        m_next = (m_next + 1) % m_slots.size();

        // Slot-Index bleibt stabil, damit Render2d die passende VAO waehlen kann.
        slot.index = index;

        Wait(slot);
        EnsureCapacity(slot, required);
        return slot;
    }

    static void release(Slot& slot) {
        if (slot.fence != nullptr) {
            glDeleteSync(slot.fence);
            slot.fence = nullptr;
        }
        slot.fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    }

    static void write(const Slot& slot, const void* data, const std::size_t size) {
        if (size == 0 || slot.buffer == 0) return;

        if (slot.mapped != nullptr) {
            std::memcpy(slot.mapped, data, size);
            glMemoryBarrier(GL_CLIENT_MAPPED_BUFFER_BARRIER_BIT);
        } else {
            glNamedBufferSubData(slot.buffer, 0, static_cast<GLsizeiptr>(size), data);
        }
    }

    static void zero(const Slot& slot, const std::size_t size) {
        if (size == 0 || slot.buffer == 0) return;

        if (slot.mapped != nullptr) {
            std::memset(slot.mapped, 0, size);
            glMemoryBarrier(GL_CLIENT_MAPPED_BUFFER_BARRIER_BIT);
        } else {
            static constexpr std::array<u8, 256> zeros{};
            std::size_t offset = 0;
            while (offset < size) {
                const std::size_t chunk = std::min(zeros.size(), size - offset);
                glNamedBufferSubData(slot.buffer, static_cast<GLintptr>(offset),
                                     static_cast<GLsizeiptr>(chunk), zeros.data());
                offset += chunk;
            }
        }
    }

private:
    static void Wait(Slot& slot) {
        if (slot.fence == nullptr) return;

        const GLenum status =
            glClientWaitSync(slot.fence, GL_SYNC_FLUSH_COMMANDS_BIT, 1000000000ull);
        if (status == GL_TIMEOUT_EXPIRED) glFinish();
        glDeleteSync(slot.fence);
        slot.fence = nullptr;
    }

    static void EnsureCapacity(Slot& slot, const std::size_t required) {
        if (slot.capacity >= required && slot.buffer != 0) return;

        if (slot.mapped != nullptr) glUnmapNamedBuffer(slot.buffer);
        if (slot.buffer != 0) glDeleteBuffers(1, &slot.buffer);

        slot.capacity = std::max<std::size_t>(required + required / 2 + 256, 4096);
        glCreateBuffers(1, &slot.buffer);
        glNamedBufferStorage(slot.buffer, static_cast<GLsizeiptr>(slot.capacity), nullptr,
                             GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT |
                                 GL_MAP_COHERENT_BIT | GL_DYNAMIC_STORAGE_BIT);
        slot.mapped = glMapNamedBufferRange(slot.buffer, 0,
                                            static_cast<GLsizeiptr>(slot.capacity),
                                            GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT |
                                                GL_MAP_COHERENT_BIT);
    }

    std::array<Slot, 3> m_slots{};
    std::size_t m_next{0};
};

}  // namespace sgl::glbuffer
