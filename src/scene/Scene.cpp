#include <sgl/scene/Scene.hpp>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <utility>

#include "sgl/scene/SceneMeta.hpp"

#include "common/Json.hpp"

namespace sgl::scene {
namespace {

std::string EscapeJson(const std::string_view text) {
    std::string escaped;
    escaped.reserve(text.size());
    for (const char ch : text) {
        switch (ch) {
        case '"': escaped += "\\\""; break;
        case '\\': escaped += "\\\\"; break;
        case '\b': escaped += "\\b"; break;
        case '\f': escaped += "\\f"; break;
        case '\n': escaped += "\\n"; break;
        case '\r': escaped += "\\r"; break;
        case '\t': escaped += "\\t"; break;
        default:
            if (static_cast<unsigned char>(ch) < 0x20) {
                char buffer[7];
                std::snprintf(buffer, sizeof(buffer), "\\u%04x",
                              static_cast<unsigned>(static_cast<unsigned char>(ch)));
                escaped += buffer;
            } else {
                escaped += ch;
            }
            break;
        }
    }
    return escaped;
}

std::string Number(const f32 value) {
    std::ostringstream stream;
    stream << std::setprecision(9) << value;
    return stream.str();
}

void AppendVec3(std::string& out, const vec3& value) {
    out += '[';
    out += Number(value.x);
    out += ", ";
    out += Number(value.y);
    out += ", ";
    out += Number(value.z);
    out += ']';
}

void AppendVec4(std::string& out, const vec4& value) {
    out += '[';
    out += Number(value.x);
    out += ", ";
    out += Number(value.y);
    out += ", ";
    out += Number(value.z);
    out += ", ";
    out += Number(value.w);
    out += ']';
}

vec3 ReadVec3(const detail::Json* node, const vec3& fallback) {
    if (node == nullptr || !node->isArray() || node->size() < 3) return fallback;
    return vec3(node->at(0).floatValue(fallback.x), node->at(1).floatValue(fallback.y),
                node->at(2).floatValue(fallback.z));
}

quat ReadQuat(const detail::Json* node, const quat& fallback) {
    if (node == nullptr || !node->isArray() || node->size() < 4) return fallback;
    return quat(node->at(0).floatValue(fallback.w), node->at(1).floatValue(fallback.x),
                node->at(2).floatValue(fallback.y), node->at(3).floatValue(fallback.z));
}

std::string EntityName(const Entity entity) {
    return std::string(entity.name().c_str());
}

}  // namespace

Scene::Scene(std::string sceneName) : name(std::move(sceneName)) {
    world.component<Tag>();
    world.component<SceneEntity>();
    world.component<Transform>();
    RegisterSceneMeta(world);

    m_fixedPhase = world.entity("FixedUpdatePhase").add(flecs::Phase).depends_on(flecs::OnUpdate);
    m_renderPhase = world.entity("RenderPhase").add(flecs::Phase).depends_on(flecs::PostUpdate);

    m_variablePipeline = world.pipeline("Variable")
                             .with(flecs::System)
                             .without(m_fixedPhase)
                             .without(m_renderPhase)
                             .build();
    m_fixedPipeline = world.pipeline("Fixed").with(flecs::System).with(m_fixedPhase).build();
    m_renderPipeline = world.pipeline("Render").with(flecs::System).with(m_renderPhase).build();
    world.set_pipeline(m_variablePipeline);

    m_transformQuery = world.query_builder<Transform, const Transform*>()
                           .term_at(1)
                           .parent()
                           .cascade()
                           .build();

    const auto updateTransform = [](Transform& transform, const Transform* parent) {
        transform.world = (parent ? parent->world : mat4(1.0f)) * transform.localMatrix();
        transform.dirty = false;
    };

    // Variable-Pipeline: vor PostUpdate/Render.
    world.system<Transform, const Transform*>("TransformSystem")
        .kind(flecs::OnValidate)
        .term_at(1)
        .parent()
        .cascade()
        .each(updateTransform);

    // Fixed-Pipeline: vor Physik (System wird vor den Nutzer-Systemen angelegt).
    world.system<Transform, const Transform*>("FixedTransformSystem")
        .kind(m_fixedPhase)
        .term_at(1)
        .parent()
        .cascade()
        .each(updateTransform);
}

Scene::~Scene() = default;

Entity Scene::createEntity(const std::string& entityName, std::string tag) {
    const Entity entity = world.entity().set<SceneEntity>(SceneEntity{m_nextOrder++});
    if (!entityName.empty()) return entity.set_name(entityName.c_str());
    if (!tag.empty()) entity.set<Tag>(Tag{std::move(tag)});
    return entity;
}

Entity Scene::duplicate(const Entity entity) {
    if (!entity.is_alive()) return kNullEntity;

    Entity copy = entity.clone();
    copy.set<SceneEntity>(SceneEntity{m_nextOrder++});

    // clone() kopiert ChildOf mit; fÃ¼r eine eigenstÃ¤ndige Kopie lÃ¶sen wir die
    // Beziehung zum ursprÃ¼nglichen Elternknoten und bauen den Teilbaum neu auf.
    const Entity parent = entity.parent();
    if (parent.is_valid()) return copy.remove(flecs::ChildOf, parent);

    const std::string entityName = EntityName(entity);
    if (!entityName.empty() && copy.is_alive()) return copy.set_name(entityName.c_str());

    std::vector<Entity> children;
    entity.children([&](const flecs::entity child) { children.push_back(child); });
    for (const Entity child : children) {
        if (const Entity childCopy = duplicate(child); childCopy.is_alive()) return childCopy.child_of(copy);
    }
    return copy;
}

void Scene::destroyEntity(const Entity entity) {
    if (entity.is_alive()) entity.destruct();
}

void Scene::clear() {
    std::vector<Entity> entities;
    world.each<SceneEntity>([&](flecs::entity entity, SceneEntity&) {
        entities.push_back(entity);
    });
    for (const Entity entity : entities) {
        if (entity.is_alive()) entity.destruct();
    }
    m_nextOrder = 0;
}

std::size_t Scene::aliveCount() const {
    std::size_t count = 0;
    const_cast<flecs::world&>(world).each<SceneEntity>(
        [&](flecs::entity, SceneEntity&) { ++count; });
    return count;
}

Entity Scene::findByName(const std::string_view entityName) const {
    if (entityName.empty()) return kNullEntity;

    // Bewusst über alle Scene-Entities suchen: flecs-Namen sind hierarchisch,
    // world.lookup() findet keine Kinder über ihren Kurznamen.
    Entity result = kNullEntity;
    const_cast<flecs::world&>(world).each<SceneEntity>(
        [&](flecs::entity entity, SceneEntity&) {
            if (result.is_valid()) return;
            if (entityName == entity.name().c_str()) result = entity;
        });
    return result;
}

std::vector<Entity> Scene::findByTag(const std::string_view tag) const {
    std::vector<Entity> result;
    world.each<Tag>([&](const flecs::entity entity, const Tag& component) {
        if (component.value == tag) result.push_back(entity);
    });
    return result;
}

void Scene::updateTransforms() const {
    m_transformQuery.each([](Transform& transform, const Transform* parent) {
        transform.world = (parent ? parent->world : mat4(1.0f)) * transform.localMatrix();
        transform.dirty = false;
    });
}

std::expected<void, std::string> Scene::saveToJson(const std::filesystem::path& path) const {
    std::vector<std::pair<u32, Entity>> ordered;
    world.each<SceneEntity>([&](flecs::entity entity, SceneEntity& marker) {
        ordered.emplace_back(marker.order, entity);
    });
    std::sort(ordered.begin(), ordered.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    std::unordered_map<u64, std::size_t> indexOf;
    indexOf.reserve(ordered.size());
    for (std::size_t i = 0; i < ordered.size(); ++i) {
        indexOf.emplace(ordered[i].second.id(), i);
    }

    std::string out;
    out += "{\n";
    out += "  \"name\": \"" + EscapeJson(name) + "\",\n";
    out += "  \"entities\": [";

    for (std::size_t i = 0; i < ordered.size(); ++i) {
        const Entity entity = ordered[i].second;
        const Tag* tag = entity.try_get<Tag>();
        const Transform* transform = entity.try_get<Transform>();
        const std::string entityName = EntityName(entity);

        out += (i == 0) ? "\n" : ",\n";
        out += "    {\n";
        out += "      \"id\": " + std::to_string(i);

        if (!entityName.empty()) {
            out += ",\n      \"name\": \"" + EscapeJson(entityName) + "\"";
        }
        if (tag != nullptr && !tag->value.empty()) {
            out += ",\n      \"tag\": \"" + EscapeJson(tag->value) + "\"";
        }
        if (const Entity parent = entity.parent(); parent.is_valid()) {
            if (const auto found = indexOf.find(parent.id()); found != indexOf.end()) {
                out += ",\n      \"parent\": " + std::to_string(found->second);
            }
        }

        if (transform != nullptr) {
            out += ",\n      \"components\": {\n";
            out += "        \"Transform\": {\n";
            out += "          \"position\": ";
            AppendVec3(out, transform->position);
            out += ",\n          \"rotation\": ";
            AppendVec4(out, vec4(transform->rotation.w, transform->rotation.x,
                                 transform->rotation.y, transform->rotation.z));
            out += ",\n          \"scale\": ";
            AppendVec3(out, transform->scale);
            out += "\n        }\n";
            out += "      }";
        }

        out += "\n    }";
    }

    if (!ordered.empty()) out += '\n';
    out += "  ]\n}\n";

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return std::unexpected("Scene konnte nicht geschrieben werden: " + path.string());
    file << out;
    if (!file.good()) {
        return std::unexpected("Fehler beim Schreiben der Scene: " + path.string());
    }
    return {};
}

std::expected<void, std::string> Scene::loadFromJson(const std::filesystem::path& path) {
    const detail::Json document = detail::Json::ParseFile(path.string());
    if (!document.isValid()) {
        return std::unexpected(
            "Scene konnte nicht gelesen werden (" + path.string() + "): " + document.error());
    }
    if (!document.isObject()) {
        return std::unexpected("Scene-JSON muss ein Objekt sein: " + path.string());
    }

    const detail::Json* entitiesNode = document.find("entities");
    if (entitiesNode != nullptr && !entitiesNode->isArray()) {
        return std::unexpected("Scene-JSON: 'entities' muss ein Array sein");
    }

    const std::string sceneName =
        document.find("name") != nullptr ? document.find("name")->string() : std::string{};

    clear();
    name = sceneName;

    std::unordered_map<i32, Entity> entityById;
    std::vector<std::pair<Entity, i32>> pendingParents;

    if (entitiesNode != nullptr) {
        entityById.reserve(static_cast<std::size_t>(entitiesNode->size()));
        for (auto i = 0; i < entitiesNode->size(); ++i) {
            const detail::Json& node = entitiesNode->at(i);
            if (!node.isObject()) {
                return std::unexpected("Scene-JSON: Entity muss ein Objekt sein");
            }

            const i32 savedId = node.find("id") != nullptr ? node.find("id")->intValue(i) : i;
            const std::string entityName =
                node.find("name") != nullptr ? node.find("name")->string() : std::string{};
            const std::string tag =
                node.find("tag") != nullptr ? node.find("tag")->string() : std::string{};

            const Entity entity = createEntity(entityName, tag);
            entityById.emplace(savedId, entity);

            const detail::Json* components = node.find("components");
            const detail::Json* transform =
                components != nullptr ? components->find("Transform") : nullptr;
            if (transform != nullptr && transform->isObject()) {
                Transform component;
                component.position =
                    ReadVec3(transform->find("position"), component.position);
                component.rotation = ReadQuat(transform->find("rotation"), component.rotation);
                component.scale = ReadVec3(transform->find("scale"), component.scale);
                component.dirty = true;
                entity.set<Transform>(component);
            }

            if (node.find("parent") != nullptr) {
                pendingParents.emplace_back(entity, node.find("parent")->intValue(-1));
            }
        }
    }

    for (const auto& [entity, parentId] : pendingParents) {
        const auto found = entityById.find(parentId);
        if (found == entityById.end()) continue;
        if (!entity.is_alive() || !found->second.is_alive()) continue;
        entity.child_of(found->second);
    }

    updateTransforms();
    events.emit(SceneLoaded{this});
    return {};
}

}  // namespace sgl::scene
