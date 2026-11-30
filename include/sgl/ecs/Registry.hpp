#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · ECS-Registry
//
// Leichtgewichtige Sparse-Set-Registry. Entities sind triviale {id, gen}-Paare;
// Komponenten liegen dicht in ihrer Storage. Eine zerstoerte Entity wird erst
// nach der naechsten Generation wiederverwendet, damit alte Handles ungueltig
// bleiben.
// ─────────────────────────────────────────────────────────────────────────────

#include <cstddef>
#include <limits>
#include <memory>
#include <stdexcept>
#include <tuple>
#include <typeindex>
#include <unordered_map>
#include <utility>
#include <vector>

#include "sgl/ecs/Entity.hpp"

namespace sgl::ecs {

class EcsError : public std::runtime_error {
public:
    explicit EcsError(const char* message) : std::runtime_error(message) {}
};

namespace detail {

class IStorage {
public:
    virtual ~IStorage() = default;
    virtual bool contains(Entity entity) const = 0;
    virtual void erase(Entity entity) = 0;
    virtual void clear() = 0;
};

template <class C>
class ComponentStorage final : public IStorage {
public:
    [[nodiscard]] bool contains(const Entity entity) const override {
        return indexOf(entity) != kInvalid;
    }

    void erase(const Entity entity) override {
        const std::size_t index = indexOf(entity);
        if (index == kInvalid) return;

        const std::size_t last = m_entities.size() - 1;
        if (index != last) {
            m_entities[index] = m_entities[last];
            m_components[index] = std::move(m_components[last]);
            m_sparse[m_entities[index].id] = index;
        }
        m_entities.pop_back();
        m_components.pop_back();
        m_sparse[entity.id] = kInvalid;
    }

    void clear() override {
        m_entities.clear();
        m_components.clear();
        m_sparse.clear();
    }

    [[nodiscard]] C* find(const Entity entity) {
        const std::size_t index = indexOf(entity);
        return index == kInvalid ? nullptr : &m_components[index];
    }

    [[nodiscard]] const C* find(const Entity entity) const {
        const std::size_t index = indexOf(entity);
        return index == kInvalid ? nullptr : &m_components[index];
    }

    template <class... Args>
    C& emplace(const Entity entity, Args&&... args) {
        if (C* existing = find(entity)) return *existing;

        if (entity.id >= m_sparse.size()) {
            m_sparse.resize(static_cast<std::size_t>(entity.id) + 1, kInvalid);
        }
        m_sparse[entity.id] = m_entities.size();
        m_entities.push_back(entity);
        m_components.emplace_back(std::forward<Args>(args)...);
        return m_components.back();
    }

    [[nodiscard]] const std::vector<Entity>& entities() const noexcept { return m_entities; }

private:
    static constexpr std::size_t kInvalid = std::numeric_limits<std::size_t>::max();

    [[nodiscard]] std::size_t indexOf(const Entity entity) const noexcept {
        if (entity.id >= m_sparse.size()) return kInvalid;
        const std::size_t index = m_sparse[entity.id];
        if (index == kInvalid || index >= m_entities.size()) return kInvalid;
        if (m_entities[index].gen != entity.gen) return kInvalid;
        return index;
    }

    std::vector<Entity> m_entities;
    std::vector<C> m_components;
    std::vector<std::size_t> m_sparse;
};

}  // namespace detail

template <class... Cs>
class View;

class Registry {
public:
    Registry() = default;

    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;
    Registry(Registry&&) noexcept = default;
    Registry& operator=(Registry&&) noexcept = default;

    [[nodiscard]] Entity create() {
        u32 id = 0;
        if (!m_free.empty()) {
            id = m_free.back();
            m_free.pop_back();
        } else {
            id = static_cast<u32>(m_generations.size());
            m_generations.push_back(0);
            m_alive.push_back(false);
        }

        m_alive[id] = true;
        ++m_aliveCount;
        return Entity{id, m_generations[id]};
    }

    void destroy(const Entity entity) {
        if (!alive(entity)) return;

        for (auto& [type, storage] : m_storages) {
            (void)type;
            storage->erase(entity);
        }

        m_alive[entity.id] = false;
        ++m_generations[entity.id];
        m_free.push_back(entity.id);
        --m_aliveCount;
    }

    [[nodiscard]] bool alive(const Entity entity) const noexcept {
        return entity.id < m_generations.size() && m_alive[entity.id] &&
               m_generations[entity.id] == entity.gen;
    }

    [[nodiscard]] std::size_t aliveCount() const noexcept { return m_aliveCount; }

    // Alle lebenden Entities in stabiler ID-Reihenfolge (fuer Serialisierung).
    [[nodiscard]] std::vector<Entity> entities() const {
        std::vector<Entity> result;
        result.reserve(m_aliveCount);
        for (u32 id = 0; id < m_generations.size(); ++id) {
            if (m_alive[id]) result.push_back(Entity{id, m_generations[id]});
        }
        return result;
    }

    template <class C, class... Args>
    C& emplace(const Entity entity, Args&&... args) {
        if (!alive(entity)) throw EcsError("emplace auf einer toten Entity");
        return storage<C>().emplace(entity, std::forward<Args>(args)...);
    }

    template <class C>
    [[nodiscard]] C* tryGet(const Entity entity) {
        if (!alive(entity)) return nullptr;
        const auto found = m_storages.find(std::type_index(typeid(C)));
        if (found == m_storages.end()) return nullptr;
        return static_cast<detail::ComponentStorage<C>*>(found->second.get())->find(entity);
    }

    template <class C>
    [[nodiscard]] const C* tryGet(const Entity entity) const {
        if (!alive(entity)) return nullptr;
        const auto found = m_storages.find(std::type_index(typeid(C)));
        if (found == m_storages.end()) return nullptr;
        return static_cast<const detail::ComponentStorage<C>*>(found->second.get())->find(entity);
    }

    template <class C>
    [[nodiscard]] C& get(const Entity entity) {
        if (C* component = tryGet<C>(entity)) return *component;
        throw EcsError("Entity hat die angeforderte Komponente nicht");
    }

    template <class C>
    [[nodiscard]] const C& get(const Entity entity) const {
        if (const C* component = tryGet<C>(entity)) return *component;
        throw EcsError("Entity hat die angeforderte Komponente nicht");
    }

    template <class C>
    [[nodiscard]] bool has(const Entity entity) const {
        return tryGet<C>(entity) != nullptr;
    }

    template <class C>
    void remove(const Entity entity) {
        const auto found = m_storages.find(std::type_index(typeid(C)));
        if (found == m_storages.end()) return;
        static_cast<detail::ComponentStorage<C>*>(found->second.get())->erase(entity);
    }

    template <class... Cs>
    [[nodiscard]] View<Cs...> view();

    template <class C>
    [[nodiscard]] detail::ComponentStorage<C>& storage() {
        const auto key = std::type_index(typeid(C));
        auto found = m_storages.find(key);
        if (found == m_storages.end()) {
            auto created = std::make_unique<detail::ComponentStorage<C>>();
            auto* raw = created.get();
            m_storages.emplace(key, std::move(created));
            return *raw;
        }
        return *static_cast<detail::ComponentStorage<C>*>(found->second.get());
    }

    void clear() {
        for (auto& [type, storage] : m_storages) {
            (void)type;
            storage->clear();
        }
        m_alive.assign(m_alive.size(), false);
        m_free.clear();
        for (u32 id = 0; id < m_generations.size(); ++id) {
            ++m_generations[id];
            m_free.push_back(id);
        }
        m_aliveCount = 0;
    }

private:
    std::vector<u32> m_generations;
    std::vector<bool> m_alive;
    std::vector<u32> m_free;
    std::size_t m_aliveCount{0};
    std::unordered_map<std::type_index, std::unique_ptr<detail::IStorage>> m_storages;
};

template <class... Cs>
class View {
public:
    explicit View(Registry& registry) : m_registry(&registry) {
        using First = std::tuple_element_t<0, std::tuple<Cs...>>;
        const auto& first = registry.template storage<First>().entities();
        m_entities.reserve(first.size());
        for (const Entity entity : first) {
            if ((registry.has<Cs>(entity) && ...)) m_entities.push_back(entity);
        }
    }

    struct Iterator {
        const View* view{nullptr};
        std::size_t index{0};

        [[nodiscard]] bool operator!=(const Iterator& other) const noexcept {
            return index != other.index;
        }
        void operator++() noexcept { ++index; }

        [[nodiscard]] std::tuple<Entity, Cs&...> operator*() const {
            const Entity entity = view->m_entities[index];
            return std::tuple<Entity, Cs&...>(entity,
                                              *view->m_registry->template tryGet<Cs>(entity)...);
        }
    };

    [[nodiscard]] Iterator begin() const noexcept { return Iterator{this, 0}; }
    [[nodiscard]] Iterator end() const noexcept { return Iterator{this, m_entities.size()}; }

private:
    Registry* m_registry{nullptr};
    std::vector<Entity> m_entities;
};

template <class... Cs>
View<Cs...> Registry::view() {
    return View<Cs...>(*this);
}

}  // namespace sgl::ecs
