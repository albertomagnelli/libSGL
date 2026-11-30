#include <sgl/scene/Scene.hpp>

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <unordered_map>
#include <utility>

#include "common/Json.hpp"

namespace sgl::scene {
namespace {

std::string EscapeJson(std::string_view text) {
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

}  // namespace

Entity Scene::createEntity(std::string entityName, std::string tag) {
    const Entity entity = registry.create();
    if (!entityName.empty()) registry.emplace<Name>(entity, Name{std::move(entityName)});
    if (!tag.empty()) registry.emplace<Tag>(entity, Tag{std::move(tag)});
    return entity;
}

void Scene::copyKnownComponents(const Entity source, const Entity target) {
    // Werte zuerst kopieren: emplace() kann den Storage-Vektor vergroessern und
    // damit Zeiger/Referenzen auf die Quelle ungueltig machen.
    if (const Name* name = registry.tryGet<Name>(source)) {
        const Name copy = *name;
        registry.emplace<Name>(target, copy);
    }
    if (const Tag* tag = registry.tryGet<Tag>(source)) {
        const Tag copy = *tag;
        registry.emplace<Tag>(target, copy);
    }
    if (const Transform* transform = registry.tryGet<Transform>(source)) {
        const vec3 position = transform->position;
        const quat rotation = transform->rotation;
        const vec3 scale = transform->scale;

        Transform& copy = registry.emplace<Transform>(target);
        copy.position = position;
        copy.rotation = rotation;
        copy.scale = scale;
        copy.parent = kNullEntity;
        copy.children.clear();
        copy.world = copy.localMatrix();
        copy.dirty = false;
    }
}

Entity Scene::duplicate(const Entity entity) {
    if (!registry.alive(entity)) return kNullEntity;

    const Entity copy = registry.create();
    copyKnownComponents(entity, copy);

    const Transform* sourceTransform = registry.tryGet<Transform>(entity);
    if (sourceTransform == nullptr) return copy;

    const std::vector<Entity> children = sourceTransform->children;
    for (const Entity child : children) {
        const Entity childCopy = duplicate(child);
        if (childCopy == kNullEntity) continue;

        // duplicate() legt Komponenten an; Referenzen neu holen.
        registry.get<Transform>(childCopy).parent = copy;
        registry.get<Transform>(copy).children.push_back(childCopy);
    }

    return copy;
}

void Scene::destroyEntity(const Entity entity) {
    if (!registry.alive(entity)) return;

    // Kinder zuerst; danach die eigene Transform erneut holen, weil das
    // Entfernen von Komponenten die Storage-Vektoren umsortiert.
    if (const Transform* transform = registry.tryGet<Transform>(entity)) {
        const std::vector<Entity> children = transform->children;
        for (const Entity child : children) destroyEntity(child);
    }

    if (const Transform* transform = registry.tryGet<Transform>(entity)) {
        if (transform->parent != kNullEntity && registry.alive(transform->parent)) {
            if (Transform* parent = registry.tryGet<Transform>(transform->parent)) {
                parent->children.erase(
                    std::remove(parent->children.begin(), parent->children.end(), entity),
                    parent->children.end());
            }
        }
    }

    registry.destroy(entity);
}

void Scene::clear() { registry.clear(); }

Entity Scene::findByName(const std::string_view entityName) const {
    for (const Entity entity : registry.entities()) {
        if (const Name* name = registry.tryGet<Name>(entity);
            name != nullptr && name->value == entityName) {
            return entity;
        }
    }
    return kNullEntity;
}

std::vector<Entity> Scene::findByTag(const std::string_view tag) const {
    std::vector<Entity> result;
    for (const Entity entity : registry.entities()) {
        if (const Tag* component = registry.tryGet<Tag>(entity);
            component != nullptr && component->value == tag) {
            result.push_back(entity);
        }
    }
    return result;
}

std::expected<void, std::string> Scene::saveToJson(const std::filesystem::path& path) const {
    const std::vector<Entity> entities = registry.entities();

    std::unordered_map<u32, std::size_t> indexOf;
    indexOf.reserve(entities.size());
    for (std::size_t i = 0; i < entities.size(); ++i) {
        indexOf.emplace(entities[i].id, i);
    }

    std::string out;
    out += "{\n";
    out += "  \"name\": \"" + EscapeJson(name) + "\",\n";
    out += "  \"entities\": [";

    for (std::size_t i = 0; i < entities.size(); ++i) {
        const Entity entity = entities[i];
        const Name* entityName = registry.tryGet<Name>(entity);
        const Tag* tag = registry.tryGet<Tag>(entity);
        const Transform* transform = registry.tryGet<Transform>(entity);

        out += (i == 0) ? "\n" : ",\n";
        out += "    {\n";
        out += "      \"id\": " + std::to_string(i);

        if (entityName != nullptr && !entityName->value.empty()) {
            out += ",\n      \"name\": \"" + EscapeJson(entityName->value) + "\"";
        }
        if (tag != nullptr && !tag->value.empty()) {
            out += ",\n      \"tag\": \"" + EscapeJson(tag->value) + "\"";
        }
        if (transform != nullptr && transform->parent != kNullEntity &&
            registry.alive(transform->parent)) {
            if (const auto found = indexOf.find(transform->parent.id); found != indexOf.end()) {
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

    if (!entities.empty()) out += '\n';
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
        for (i32 i = 0; i < entitiesNode->size(); ++i) {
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
                Transform& component = registry.emplace<Transform>(entity);
                component.position =
                    ReadVec3(transform->find("position"), component.position);
                component.rotation = ReadQuat(transform->find("rotation"), component.rotation);
                component.scale = ReadVec3(transform->find("scale"), component.scale);
                component.dirty = true;
            }

            if (node.find("parent") != nullptr) {
                pendingParents.emplace_back(entity, node.find("parent")->intValue(-1));
            }
        }
    }

    for (const auto& [entity, parentId] : pendingParents) {
        const auto found = entityById.find(parentId);
        if (found == entityById.end()) continue;
        if (!registry.has<Transform>(entity) || !registry.has<Transform>(found->second)) continue;

        registry.get<Transform>(entity).parent = found->second;
        registry.get<Transform>(found->second).children.push_back(entity);
    }

    ecs::TransformSystem::update(registry);
    events.emit(SceneLoaded{this});
    return {};
}

}  // namespace sgl::scene
