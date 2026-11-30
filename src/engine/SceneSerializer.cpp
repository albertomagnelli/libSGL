#include <sgl/engine/SceneSerializer.hpp>

#include <sgl/engine/AudioSystem.hpp>
#include <sgl/engine/ParticleSystem.hpp>
#include <sgl/engine/PhysicsSystem.hpp>
#include <sgl/engine/RenderComponents.hpp>
#include <sgl/engine/UiSystem.hpp>

#include <fstream>
#include <iterator>
#include <unordered_map>
#include <utility>
#include <vector>

#include "common/Json.hpp"
#include "common/JsonBuilder.hpp"

namespace sgl::engine {
namespace {

using detail::Json;
using detail::JsonBuilder;
using ecs::Entity;
using ecs::kNullEntity;
using ecs::Transform;

f32 ReadFloat(const Json* node, const f32 fallback = 0.0f) {
    return node != nullptr ? node->floatValue(fallback) : fallback;
}

i32 ReadInt(const Json* node, const i32 fallback = 0) {
    return node != nullptr ? node->intValue(fallback) : fallback;
}

bool ReadBool(const Json* node, const bool fallback = false) {
    return node != nullptr ? node->boolValue(fallback) : fallback;
}

std::string ReadString(const Json* node) {
    return node != nullptr && node->isString() ? node->string() : std::string{};
}

vec3 ReadVec3(const Json* node, const vec3& fallback = vec3(0.0f)) {
    if (node == nullptr || !node->isArray() || node->size() < 3) return fallback;
    return vec3(node->at(0).floatValue(fallback.x), node->at(1).floatValue(fallback.y),
                node->at(2).floatValue(fallback.z));
}

vec2 ReadVec2(const Json* node, const vec2& fallback = vec2(0.0f)) {
    if (node == nullptr || !node->isArray() || node->size() < 2) return fallback;
    return vec2(node->at(0).floatValue(fallback.x), node->at(1).floatValue(fallback.y));
}

Aabb2d ReadAabb2d(const Json* node, const Aabb2d& fallback = {}) {
    if (node == nullptr || !node->isObject()) return fallback;
    return Aabb2d{ReadVec2(node->find("min"), fallback.min),
                  ReadVec2(node->find("max"), fallback.max)};
}

Aabb3d ReadAabb3d(const Json* node, const Aabb3d& fallback = {}) {
    if (node == nullptr || !node->isObject()) return fallback;
    return Aabb3d{ReadVec3(node->find("min"), fallback.min),
                  ReadVec3(node->find("max"), fallback.max)};
}

Motion2d ReadMotion2d(const Json* node, const Motion2d& fallback = {}) {
    Motion2d motion = fallback;
    if (node == nullptr || !node->isObject()) return motion;
    motion.velocity = ReadVec2(node->find("velocity"), motion.velocity);
    motion.restitution = ReadFloat(node->find("restitution"), motion.restitution);
    motion.friction = ReadFloat(node->find("friction"), motion.friction);
    motion.gravityScale = ReadFloat(node->find("gravityScale"), motion.gravityScale);
    return motion;
}

Motion3d ReadMotion3d(const Json* node, const Motion3d& fallback = {}) {
    Motion3d motion = fallback;
    if (node == nullptr || !node->isObject()) return motion;
    motion.velocity = ReadVec3(node->find("velocity"), motion.velocity);
    motion.restitution = ReadFloat(node->find("restitution"), motion.restitution);
    motion.friction = ReadFloat(node->find("friction"), motion.friction);
    motion.gravityScale = ReadFloat(node->find("gravityScale"), motion.gravityScale);
    return motion;
}

quat ReadQuat(const Json* node, const quat& fallback = quat(1.0f, 0.0f, 0.0f, 0.0f)) {
    if (node == nullptr || !node->isArray() || node->size() < 4) return fallback;
    return quat(node->at(0).floatValue(fallback.w), node->at(1).floatValue(fallback.x),
                node->at(2).floatValue(fallback.y), node->at(3).floatValue(fallback.z));
}

Color ReadColor(const Json* node, const Color& fallback = WHITE) {
    if (node == nullptr || !node->isArray() || node->size() < 4) return fallback;
    return Color{static_cast<u8>(node->at(0).intValue(fallback.r)),
                 static_cast<u8>(node->at(1).intValue(fallback.g)),
                 static_cast<u8>(node->at(2).intValue(fallback.b)),
                 static_cast<u8>(node->at(3).intValue(fallback.a))};
}

Rectangle ReadRect(const Json* node, const Rectangle& fallback = {}) {
    if (node == nullptr || !node->isArray() || node->size() < 4) return fallback;
    return Rectangle{node->at(0).floatValue(fallback.x), node->at(1).floatValue(fallback.y),
                     node->at(2).floatValue(fallback.width),
                     node->at(3).floatValue(fallback.height)};
}

JsonBuilder WriteVec3(const vec3& value) {
    JsonBuilder array = JsonBuilder::Array();
    array.push(JsonBuilder::Number(value.x));
    array.push(JsonBuilder::Number(value.y));
    array.push(JsonBuilder::Number(value.z));
    return array;
}

JsonBuilder WriteVec2(const vec2& value) {
    JsonBuilder array = JsonBuilder::Array();
    array.push(JsonBuilder::Number(value.x));
    array.push(JsonBuilder::Number(value.y));
    return array;
}

JsonBuilder WriteAabb2d(const Aabb2d& box) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("min", WriteVec2(box.min));
    object.set("max", WriteVec2(box.max));
    return object;
}

JsonBuilder WriteAabb3d(const Aabb3d& box) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("min", WriteVec3(box.min));
    object.set("max", WriteVec3(box.max));
    return object;
}

JsonBuilder WriteMotion2d(const Motion2d& motion) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("velocity", WriteVec2(motion.velocity));
    object.set("restitution", JsonBuilder::Number(motion.restitution));
    object.set("friction", JsonBuilder::Number(motion.friction));
    object.set("gravityScale", JsonBuilder::Number(motion.gravityScale));
    return object;
}

JsonBuilder WriteMotion3d(const Motion3d& motion) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("velocity", WriteVec3(motion.velocity));
    object.set("restitution", JsonBuilder::Number(motion.restitution));
    object.set("friction", JsonBuilder::Number(motion.friction));
    object.set("gravityScale", JsonBuilder::Number(motion.gravityScale));
    return object;
}

JsonBuilder WriteVec4(const vec4& value) {
    JsonBuilder array = JsonBuilder::Array();
    array.push(JsonBuilder::Number(value.x));
    array.push(JsonBuilder::Number(value.y));
    array.push(JsonBuilder::Number(value.z));
    array.push(JsonBuilder::Number(value.w));
    return array;
}

JsonBuilder WriteQuat(const quat& value) {
    return WriteVec4(vec4(value.w, value.x, value.y, value.z));
}

JsonBuilder WriteColor(const Color& value) {
    JsonBuilder array = JsonBuilder::Array();
    array.push(JsonBuilder::Integer(value.r));
    array.push(JsonBuilder::Integer(value.g));
    array.push(JsonBuilder::Integer(value.b));
    array.push(JsonBuilder::Integer(value.a));
    return array;
}

JsonBuilder WriteRect(const Rectangle& value) {
    JsonBuilder array = JsonBuilder::Array();
    array.push(JsonBuilder::Number(value.x));
    array.push(JsonBuilder::Number(value.y));
    array.push(JsonBuilder::Number(value.width));
    array.push(JsonBuilder::Number(value.height));
    return array;
}

JsonBuilder WriteRigidbody2d(const Rigidbody2d& body) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("motion", WriteMotion2d(body.motion));
    object.set("isKinematic", JsonBuilder::Boolean(body.isKinematic));
    object.set("grounded", JsonBuilder::Boolean(body.grounded));
    object.set("collisions", JsonBuilder::Integer(body.collisions));
    return object;
}

JsonBuilder WriteRigidbody3d(const Rigidbody3d& body) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("motion", WriteMotion3d(body.motion));
    object.set("isKinematic", JsonBuilder::Boolean(body.isKinematic));
    object.set("grounded", JsonBuilder::Boolean(body.grounded));
    object.set("collisions", JsonBuilder::Integer(body.collisions));
    return object;
}

JsonBuilder WriteCollider2d(const Collider2d& collider) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("shape", WriteAabb2d(collider.shape));
    object.set("isTrigger", JsonBuilder::Boolean(collider.isTrigger));
    return object;
}

JsonBuilder WriteCollider3d(const Collider3d& collider) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("shape", WriteAabb3d(collider.shape));
    object.set("isTrigger", JsonBuilder::Boolean(collider.isTrigger));
    return object;
}

JsonBuilder WriteAudioSource(const AudioSource& source) {
    JsonBuilder object = JsonBuilder::Object();
    if (!source.soundPath.empty()) object.set("sound", JsonBuilder::String(source.soundPath));
    object.set("loop", JsonBuilder::Boolean(source.loop));
    object.set("playOnStart", JsonBuilder::Boolean(source.playOnStart));
    object.set("playing", JsonBuilder::Boolean(source.playing));
    object.set("volume", JsonBuilder::Number(source.volume));
    object.set("spatial", JsonBuilder::Boolean(source.spatial));
    object.set("position", WriteVec3(source.position));
    return object;
}

JsonBuilder WriteAudioListener(const AudioListenerComponent& listener) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("primary", JsonBuilder::Boolean(listener.primary));

    JsonBuilder data = JsonBuilder::Object();
    data.set("position", WriteVec3(listener.listener.position));
    data.set("forward", WriteVec3(listener.listener.forward));
    data.set("up", WriteVec3(listener.listener.up));
    data.set("velocity", WriteVec3(listener.listener.velocity));
    object.set("listener", std::move(data));
    return object;
}

JsonBuilder WriteParticleEmitter(const ParticleEmitter& emitter) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("position", WriteVec3(emitter.position));
    object.set("velocity", WriteVec3(emitter.velocity));
    object.set("gravity", WriteVec3(emitter.gravity));
    object.set("startColor", WriteColor(emitter.startColor));
    object.set("endColor", WriteColor(emitter.endColor));
    object.set("lifetime", JsonBuilder::Number(emitter.lifetime));
    object.set("startSize", JsonBuilder::Number(emitter.startSize));
    object.set("endSize", JsonBuilder::Number(emitter.endSize));
    object.set("emissionRate", JsonBuilder::Number(emitter.emissionRate));
    object.set("speed", JsonBuilder::Number(emitter.speed));
    object.set("maxParticles", JsonBuilder::Integer(emitter.maxParticles));
    object.set("shape", JsonBuilder::Integer(static_cast<i32>(emitter.shape)));
    object.set("shapeSize", WriteVec3(emitter.shapeSize));
    object.set("active", JsonBuilder::Boolean(emitter.active));
    return object;
}

JsonBuilder WriteUiElement(const UiElement& element) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("type", JsonBuilder::Integer(static_cast<i32>(element.type)));
    object.set("id", JsonBuilder::String(element.id));
    object.set("text", JsonBuilder::String(element.text));
    object.set("rect", WriteRect(element.rect));
    object.set("anchor", JsonBuilder::Integer(static_cast<i32>(element.anchor)));
    object.set("offset", WriteVec2(element.offset));
    object.set("visible", JsonBuilder::Boolean(element.visible));
    object.set("enabled", JsonBuilder::Boolean(element.enabled));
    object.set("checked", JsonBuilder::Boolean(element.checked));
    object.set("value", JsonBuilder::Number(element.value));
    object.set("minValue", JsonBuilder::Number(element.minValue));
    object.set("maxValue", JsonBuilder::Number(element.maxValue));
    return object;
}

JsonBuilder WriteTransform(const Transform& transform) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("position", WriteVec3(transform.position));
    object.set("rotation", WriteQuat(transform.rotation));
    object.set("scale", WriteVec3(transform.scale));
    return object;
}

JsonBuilder WriteCamera3d(const Camera3d& camera) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("position", WriteVec3(camera.position));
    object.set("target", WriteVec3(camera.target));
    object.set("up", WriteVec3(camera.up));
    object.set("fovYDegrees", JsonBuilder::Number(camera.fovYDegrees));
    object.set("nearPlane", JsonBuilder::Number(camera.nearPlane));
    object.set("farPlane", JsonBuilder::Number(camera.farPlane));
    object.set("aspect", JsonBuilder::Number(camera.aspect));
    return object;
}

JsonBuilder WriteCamera2d(const Camera2d& camera) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("position", WriteVec3(vec3(camera.position.x, camera.position.y, 0.0f)));
    object.set("rotationDegrees", JsonBuilder::Number(camera.rotationDegrees));
    object.set("zoom", JsonBuilder::Number(camera.zoom));
    return object;
}

JsonBuilder WriteCamera(const Camera& camera) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("is3d", JsonBuilder::Boolean(camera.is3d));
    object.set("primary", JsonBuilder::Boolean(camera.primary));
    object.set("camera3d", WriteCamera3d(camera.camera3d));
    object.set("camera2d", WriteCamera2d(camera.camera2d));
    return object;
}

JsonBuilder WriteLight(const Light3d& light) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("type", JsonBuilder::Integer(static_cast<i32>(light.type)));
    object.set("position", WriteVec3(light.position));
    object.set("direction", WriteVec3(light.direction));
    object.set("color", WriteVec3(light.color));
    object.set("intensity", JsonBuilder::Number(light.intensity));
    object.set("range", JsonBuilder::Number(light.range));
    object.set("innerConeDegrees", JsonBuilder::Number(light.innerConeDegrees));
    object.set("outerConeDegrees", JsonBuilder::Number(light.outerConeDegrees));
    object.set("castsShadow", JsonBuilder::Boolean(light.castsShadow));
    return object;
}

JsonBuilder WriteSpriteRenderer(const SpriteRenderer& sprite) {
    JsonBuilder object = JsonBuilder::Object();
    if (!sprite.texturePath.empty()) {
        object.set("texture", JsonBuilder::String(sprite.texturePath));
    }
    object.set("tint", WriteColor(sprite.tint));
    object.set("source", WriteRect(sprite.source));
    object.set("visible", JsonBuilder::Boolean(sprite.visible));
    object.set("sortingOrder", JsonBuilder::Integer(sprite.sortingOrder));
    return object;
}

JsonBuilder WriteMeshRenderer(const MeshRenderer& mesh) {
    JsonBuilder object = JsonBuilder::Object();
    if (!mesh.meshPath.empty()) object.set("mesh", JsonBuilder::String(mesh.meshPath));
    if (!mesh.materialPath.empty()) {
        object.set("material", JsonBuilder::String(mesh.materialPath));
    }
    object.set("castShadow", JsonBuilder::Boolean(mesh.castShadow));
    object.set("visible", JsonBuilder::Boolean(mesh.visible));
    return object;
}

JsonBuilder WriteText2d(const Text2d& text) {
    JsonBuilder object = JsonBuilder::Object();
    object.set("text", JsonBuilder::String(text.text));
    object.set("size", JsonBuilder::Number(text.size));
    object.set("color", WriteColor(text.color));
    object.set("visible", JsonBuilder::Boolean(text.visible));
    object.set("sortingOrder", JsonBuilder::Integer(text.sortingOrder));

    JsonBuilder options = JsonBuilder::Object();
    options.set("maxWidth", JsonBuilder::Number(text.options.maxWidth));
    options.set("lineSpacing", JsonBuilder::Number(text.options.lineSpacing));
    options.set("align", JsonBuilder::Integer(static_cast<i32>(text.options.align)));
    object.set("options", std::move(options));
    return object;
}

void WriteComponents(const scene::Scene& scene, const Entity entity, JsonBuilder& components) {
    if (const Transform* transform = scene.registry.tryGet<Transform>(entity)) {
        components.set("Transform", WriteTransform(*transform));
    }
    if (const Camera* camera = scene.registry.tryGet<Camera>(entity)) {
        components.set("Camera", WriteCamera(*camera));
    }
    if (const Light* light = scene.registry.tryGet<Light>(entity)) {
        components.set("Light", WriteLight(light->data));
    }
    if (const SpriteRenderer* sprite = scene.registry.tryGet<SpriteRenderer>(entity)) {
        components.set("SpriteRenderer", WriteSpriteRenderer(*sprite));
    }
    if (const MeshRenderer* mesh = scene.registry.tryGet<MeshRenderer>(entity)) {
        components.set("MeshRenderer", WriteMeshRenderer(*mesh));
    }
    if (const Text2d* text = scene.registry.tryGet<Text2d>(entity)) {
        components.set("Text2d", WriteText2d(*text));
    }
    if (const Rigidbody2d* body = scene.registry.tryGet<Rigidbody2d>(entity)) {
        components.set("Rigidbody2d", WriteRigidbody2d(*body));
    }
    if (const Collider2d* collider = scene.registry.tryGet<Collider2d>(entity)) {
        components.set("Collider2d", WriteCollider2d(*collider));
    }
    if (const Rigidbody3d* body = scene.registry.tryGet<Rigidbody3d>(entity)) {
        components.set("Rigidbody3d", WriteRigidbody3d(*body));
    }
    if (const Collider3d* collider = scene.registry.tryGet<Collider3d>(entity)) {
        components.set("Collider3d", WriteCollider3d(*collider));
    }
    if (const AudioSource* source = scene.registry.tryGet<AudioSource>(entity)) {
        components.set("AudioSource", WriteAudioSource(*source));
    }
    if (const AudioListenerComponent* listener =
            scene.registry.tryGet<AudioListenerComponent>(entity)) {
        components.set("AudioListenerComponent", WriteAudioListener(*listener));
    }
    if (const ParticleEmitter* emitter = scene.registry.tryGet<ParticleEmitter>(entity)) {
        components.set("ParticleEmitter", WriteParticleEmitter(*emitter));
    }
    if (const UiElement* element = scene.registry.tryGet<UiElement>(entity)) {
        components.set("UiElement", WriteUiElement(*element));
    }
}

void ReadRigidbody2d(const Json& node, Rigidbody2d& body) {
    body.motion = ReadMotion2d(node.find("motion"), body.motion);
    body.isKinematic = ReadBool(node.find("isKinematic"), body.isKinematic);
    body.grounded = ReadBool(node.find("grounded"), body.grounded);
    body.collisions = static_cast<u32>(ReadInt(node.find("collisions"),
                                               static_cast<i32>(body.collisions)));
}

void ReadRigidbody3d(const Json& node, Rigidbody3d& body) {
    body.motion = ReadMotion3d(node.find("motion"), body.motion);
    body.isKinematic = ReadBool(node.find("isKinematic"), body.isKinematic);
    body.grounded = ReadBool(node.find("grounded"), body.grounded);
    body.collisions = static_cast<u32>(ReadInt(node.find("collisions"),
                                               static_cast<i32>(body.collisions)));
}

void ReadCollider2d(const Json& node, Collider2d& collider) {
    collider.shape = ReadAabb2d(node.find("shape"), collider.shape);
    collider.isTrigger = ReadBool(node.find("isTrigger"), collider.isTrigger);
}

void ReadCollider3d(const Json& node, Collider3d& collider) {
    collider.shape = ReadAabb3d(node.find("shape"), collider.shape);
    collider.isTrigger = ReadBool(node.find("isTrigger"), collider.isTrigger);
}

void ReadAudioSource(const Json& node, AudioSource& source) {
    source.soundPath = ReadString(node.find("sound"));
    source.loop = ReadBool(node.find("loop"), source.loop);
    source.playOnStart = ReadBool(node.find("playOnStart"), source.playOnStart);
    source.playing = ReadBool(node.find("playing"), source.playing);
    source.volume = ReadFloat(node.find("volume"), source.volume);
    source.spatial = ReadBool(node.find("spatial"), source.spatial);
    source.position = ReadVec3(node.find("position"), source.position);
}

void ReadAudioListener(const Json& node, AudioListenerComponent& listener) {
    listener.primary = ReadBool(node.find("primary"), listener.primary);
    if (const Json* data = node.find("listener"); data != nullptr) {
        listener.listener.position = ReadVec3(data->find("position"), listener.listener.position);
        listener.listener.forward = ReadVec3(data->find("forward"), listener.listener.forward);
        listener.listener.up = ReadVec3(data->find("up"), listener.listener.up);
        listener.listener.velocity = ReadVec3(data->find("velocity"), listener.listener.velocity);
    }
}

void ReadParticleEmitter(const Json& node, ParticleEmitter& emitter) {
    emitter.position = ReadVec3(node.find("position"), emitter.position);
    emitter.velocity = ReadVec3(node.find("velocity"), emitter.velocity);
    emitter.gravity = ReadVec3(node.find("gravity"), emitter.gravity);
    emitter.startColor = ReadColor(node.find("startColor"), emitter.startColor);
    emitter.endColor = ReadColor(node.find("endColor"), emitter.endColor);
    emitter.lifetime = ReadFloat(node.find("lifetime"), emitter.lifetime);
    emitter.startSize = ReadFloat(node.find("startSize"), emitter.startSize);
    emitter.endSize = ReadFloat(node.find("endSize"), emitter.endSize);
    emitter.emissionRate = ReadFloat(node.find("emissionRate"), emitter.emissionRate);
    emitter.speed = ReadFloat(node.find("speed"), emitter.speed);
    emitter.maxParticles = static_cast<u32>(
        ReadInt(node.find("maxParticles"), static_cast<i32>(emitter.maxParticles)));
    emitter.shape = static_cast<ParticleShape>(
        ReadInt(node.find("shape"), static_cast<i32>(emitter.shape)));
    emitter.shapeSize = ReadVec3(node.find("shapeSize"), emitter.shapeSize);
    emitter.active = ReadBool(node.find("active"), emitter.active);
}

void ReadUiElement(const Json& node, UiElement& element) {
    element.type = static_cast<UiElementType>(
        ReadInt(node.find("type"), static_cast<i32>(element.type)));
    element.id = ReadString(node.find("id"));
    element.text = ReadString(node.find("text"));
    element.rect = ReadRect(node.find("rect"), element.rect);
    element.anchor = static_cast<UiAnchor>(
        ReadInt(node.find("anchor"), static_cast<i32>(element.anchor)));
    element.offset = ReadVec2(node.find("offset"), element.offset);
    element.visible = ReadBool(node.find("visible"), element.visible);
    element.enabled = ReadBool(node.find("enabled"), element.enabled);
    element.checked = ReadBool(node.find("checked"), element.checked);
    element.value = ReadFloat(node.find("value"), element.value);
    element.minValue = ReadFloat(node.find("minValue"), element.minValue);
    element.maxValue = ReadFloat(node.find("maxValue"), element.maxValue);
}

void ReadCamera(const Json& node, Camera& camera) {
    camera.is3d = ReadBool(node.find("is3d"), camera.is3d);
    camera.primary = ReadBool(node.find("primary"), camera.primary);

    if (const Json* camera3d = node.find("camera3d"); camera3d != nullptr) {
        camera.camera3d.position = ReadVec3(camera3d->find("position"), camera.camera3d.position);
        camera.camera3d.target = ReadVec3(camera3d->find("target"), camera.camera3d.target);
        camera.camera3d.up = ReadVec3(camera3d->find("up"), camera.camera3d.up);
        camera.camera3d.fovYDegrees =
            ReadFloat(camera3d->find("fovYDegrees"), camera.camera3d.fovYDegrees);
        camera.camera3d.nearPlane =
            ReadFloat(camera3d->find("nearPlane"), camera.camera3d.nearPlane);
        camera.camera3d.farPlane =
            ReadFloat(camera3d->find("farPlane"), camera.camera3d.farPlane);
        camera.camera3d.aspect = ReadFloat(camera3d->find("aspect"), camera.camera3d.aspect);
    }

    if (const Json* camera2d = node.find("camera2d"); camera2d != nullptr) {
        const vec3 position = ReadVec3(camera2d->find("position"),
                                       vec3(camera.camera2d.position.x,
                                            camera.camera2d.position.y, 0.0f));
        camera.camera2d.position = vec2(position.x, position.y);
        camera.camera2d.rotationDegrees =
            ReadFloat(camera2d->find("rotationDegrees"), camera.camera2d.rotationDegrees);
        camera.camera2d.zoom = ReadFloat(camera2d->find("zoom"), camera.camera2d.zoom);
    }
}

void ReadLight(const Json& node, Light3d& light) {
    light.type = static_cast<LightType>(ReadInt(node.find("type"), static_cast<i32>(light.type)));
    light.position = ReadVec3(node.find("position"), light.position);
    light.direction = ReadVec3(node.find("direction"), light.direction);
    light.color = ReadVec3(node.find("color"), light.color);
    light.intensity = ReadFloat(node.find("intensity"), light.intensity);
    light.range = ReadFloat(node.find("range"), light.range);
    light.innerConeDegrees = ReadFloat(node.find("innerConeDegrees"), light.innerConeDegrees);
    light.outerConeDegrees = ReadFloat(node.find("outerConeDegrees"), light.outerConeDegrees);
    light.castsShadow = ReadBool(node.find("castsShadow"), light.castsShadow);
}

void ReadSpriteRenderer(const Json& node, SpriteRenderer& sprite,
                        const SceneLoadOptions& options) {
    sprite.texturePath = ReadString(node.find("texture"));
    sprite.tint = ReadColor(node.find("tint"), sprite.tint);
    sprite.source = ReadRect(node.find("source"), sprite.source);
    sprite.visible = ReadBool(node.find("visible"), sprite.visible);
    sprite.sortingOrder = ReadInt(node.find("sortingOrder"), sprite.sortingOrder);

    if (!sprite.texturePath.empty() && options.loadTexture) {
        sprite.texture = options.loadTexture(sprite.texturePath);
    }
}

void ReadMeshRenderer(const Json& node, MeshRenderer& mesh, const SceneLoadOptions& options) {
    mesh.meshPath = ReadString(node.find("mesh"));
    mesh.materialPath = ReadString(node.find("material"));
    mesh.castShadow = ReadBool(node.find("castShadow"), mesh.castShadow);
    mesh.visible = ReadBool(node.find("visible"), mesh.visible);

    if (!mesh.meshPath.empty() && options.loadMesh) {
        mesh.mesh = options.loadMesh(mesh.meshPath);
    }
    if (!mesh.materialPath.empty() && options.loadMaterial) {
        mesh.material = options.loadMaterial(mesh.materialPath);
    }
}

void ReadText2d(const Json& node, Text2d& text) {
    text.text = ReadString(node.find("text"));
    text.size = ReadFloat(node.find("size"), text.size);
    text.color = ReadColor(node.find("color"), text.color);
    text.visible = ReadBool(node.find("visible"), text.visible);
    text.sortingOrder = ReadInt(node.find("sortingOrder"), text.sortingOrder);

    if (const Json* options = node.find("options"); options != nullptr) {
        text.options.maxWidth = ReadFloat(options->find("maxWidth"), text.options.maxWidth);
        text.options.lineSpacing =
            ReadFloat(options->find("lineSpacing"), text.options.lineSpacing);
        text.options.align =
            static_cast<TextAlign>(ReadInt(options->find("align"),
                                           static_cast<i32>(text.options.align)));
    }
}

void ReadComponents(scene::Scene& scene, const Entity entity, const Json& components,
                    const SceneLoadOptions& options) {
    if (const Json* transform = components.find("Transform"); transform != nullptr) {
        Transform& component = scene.registry.emplace<Transform>(entity);
        component.position = ReadVec3(transform->find("position"), component.position);
        component.rotation = ReadQuat(transform->find("rotation"), component.rotation);
        component.scale = ReadVec3(transform->find("scale"), component.scale);
        component.dirty = true;
    }
    if (const Json* camera = components.find("Camera"); camera != nullptr) {
        Camera& component = scene.registry.emplace<Camera>(entity);
        ReadCamera(*camera, component);
    }
    if (const Json* light = components.find("Light"); light != nullptr) {
        Light& component = scene.registry.emplace<Light>(entity);
        ReadLight(*light, component.data);
    }
    if (const Json* sprite = components.find("SpriteRenderer"); sprite != nullptr) {
        SpriteRenderer& component = scene.registry.emplace<SpriteRenderer>(entity);
        ReadSpriteRenderer(*sprite, component, options);
    }
    if (const Json* mesh = components.find("MeshRenderer"); mesh != nullptr) {
        MeshRenderer& component = scene.registry.emplace<MeshRenderer>(entity);
        ReadMeshRenderer(*mesh, component, options);
    }
    if (const Json* text = components.find("Text2d"); text != nullptr) {
        Text2d& component = scene.registry.emplace<Text2d>(entity);
        ReadText2d(*text, component);
    }
    if (const Json* body = components.find("Rigidbody2d"); body != nullptr) {
        ReadRigidbody2d(*body, scene.registry.emplace<Rigidbody2d>(entity));
    }
    if (const Json* collider = components.find("Collider2d"); collider != nullptr) {
        ReadCollider2d(*collider, scene.registry.emplace<Collider2d>(entity));
    }
    if (const Json* body = components.find("Rigidbody3d"); body != nullptr) {
        ReadRigidbody3d(*body, scene.registry.emplace<Rigidbody3d>(entity));
    }
    if (const Json* collider = components.find("Collider3d"); collider != nullptr) {
        ReadCollider3d(*collider, scene.registry.emplace<Collider3d>(entity));
    }
    if (const Json* source = components.find("AudioSource"); source != nullptr) {
        ReadAudioSource(*source, scene.registry.emplace<AudioSource>(entity));
    }
    if (const Json* listener = components.find("AudioListenerComponent"); listener != nullptr) {
        ReadAudioListener(*listener,
                          scene.registry.emplace<AudioListenerComponent>(entity));
    }
    if (const Json* emitter = components.find("ParticleEmitter"); emitter != nullptr) {
        ReadParticleEmitter(*emitter, scene.registry.emplace<ParticleEmitter>(entity));
    }
    if (const Json* element = components.find("UiElement"); element != nullptr) {
        ReadUiElement(*element, scene.registry.emplace<UiElement>(entity));
    }
}

}  // namespace

std::expected<std::string, std::string> SceneSerializer::toJson(const scene::Scene& scene) {
    const std::vector<Entity> entities = scene.registry.entities();

    std::unordered_map<u32, std::size_t> indexOf;
    indexOf.reserve(entities.size());
    for (std::size_t i = 0; i < entities.size(); ++i) indexOf.emplace(entities[i].id, i);

    JsonBuilder root = JsonBuilder::Object();
    root.set("name", JsonBuilder::String(scene.name));

    JsonBuilder entityArray = JsonBuilder::Array();
    for (std::size_t i = 0; i < entities.size(); ++i) {
        const Entity entity = entities[i];

        JsonBuilder object = JsonBuilder::Object();
        object.set("id", JsonBuilder::Integer(static_cast<i64>(i)));

        if (const ecs::Name* name = scene.registry.tryGet<ecs::Name>(entity);
            name != nullptr && !name->value.empty()) {
            object.set("name", JsonBuilder::String(name->value));
        }
        if (const ecs::Tag* tag = scene.registry.tryGet<ecs::Tag>(entity);
            tag != nullptr && !tag->value.empty()) {
            object.set("tag", JsonBuilder::String(tag->value));
        }
        if (const Transform* transform = scene.registry.tryGet<Transform>(entity);
            transform != nullptr && transform->parent != kNullEntity &&
            scene.registry.alive(transform->parent)) {
            if (const auto found = indexOf.find(transform->parent.id);
                found != indexOf.end()) {
                object.set("parent", JsonBuilder::Integer(static_cast<i64>(found->second)));
            }
        }

        JsonBuilder components = JsonBuilder::Object();
        WriteComponents(scene, entity, components);
        object.set("components", std::move(components));

        entityArray.push(std::move(object));
    }

    root.set("entities", std::move(entityArray));
    return root.dump();
}

std::expected<void, std::string> SceneSerializer::fromJson(scene::Scene& scene,
                                                           const std::string_view text,
                                                           const SceneLoadOptions& options) {
    const Json document = Json::Parse(text);
    if (!document.isValid()) {
        return std::unexpected("Scene-JSON ungueltig: " + document.error());
    }
    if (!document.isObject()) {
        return std::unexpected("Scene-JSON muss ein Objekt sein");
    }

    const Json* entitiesNode = document.find("entities");
    if (entitiesNode != nullptr && !entitiesNode->isArray()) {
        return std::unexpected("Scene-JSON: 'entities' muss ein Array sein");
    }

    scene.clear();
    scene.name = ReadString(document.find("name"));

    std::unordered_map<i32, Entity> entityById;
    std::vector<std::pair<Entity, i32>> pendingParents;

    if (entitiesNode != nullptr) {
        entityById.reserve(static_cast<std::size_t>(entitiesNode->size()));
        for (i32 i = 0; i < entitiesNode->size(); ++i) {
            const Json& node = entitiesNode->at(i);
            if (!node.isObject()) {
                return std::unexpected("Scene-JSON: Entity muss ein Objekt sein");
            }

            const i32 savedId = ReadInt(node.find("id"), i);
            const Entity entity =
                scene.createEntity(ReadString(node.find("name")), ReadString(node.find("tag")));
            entityById.emplace(savedId, entity);

            if (const Json* components = node.find("components");
                components != nullptr && components->isObject()) {
                ReadComponents(scene, entity, *components, options);
            }

            if (node.find("parent") != nullptr) {
                pendingParents.emplace_back(entity, ReadInt(node.find("parent"), -1));
            }
        }
    }

    for (const auto& [entity, parentId] : pendingParents) {
        const auto found = entityById.find(parentId);
        if (found == entityById.end()) continue;
        if (!scene.registry.has<Transform>(entity) ||
            !scene.registry.has<Transform>(found->second)) {
            continue;
        }
        scene.registry.get<Transform>(entity).parent = found->second;
        scene.registry.get<Transform>(found->second).children.push_back(entity);
    }

    ecs::TransformSystem::update(scene.registry);
    scene.events.emit(SceneLoaded{&scene});
    return {};
}

std::expected<void, std::string> SceneSerializer::save(const scene::Scene& scene,
                                                       const std::filesystem::path& path) {
    auto json = toJson(scene);
    if (!json) return std::unexpected(std::move(json).error());

    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        return std::unexpected("Scene konnte nicht geschrieben werden: " + path.string());
    }
    file << *json;
    if (!file.good()) {
        return std::unexpected("Fehler beim Schreiben der Scene: " + path.string());
    }
    return {};
}

std::expected<void, std::string> SceneSerializer::load(scene::Scene& scene,
                                                       const std::filesystem::path& path,
                                                       const SceneLoadOptions& options) {
    const Json document = Json::ParseFile(path.string());
    if (!document.isValid()) {
        return std::unexpected("Scene konnte nicht gelesen werden (" + path.string() +
                               "): " + document.error());
    }

    // fromJson parst erneut; der Pfad-Fehler bleibt so konsistent.
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::unexpected("Scene konnte nicht gelesen werden: " + path.string());
    }
    std::string text((std::istreambuf_iterator<char>(file)),
                     std::istreambuf_iterator<char>());
    return fromJson(scene, text, options);
}

}  // namespace sgl::engine
