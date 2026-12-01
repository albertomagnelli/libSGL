#include <sgl/scene/SceneMeta.hpp>

#include <sgl/Color.hpp>
#include <sgl/Physics2d.hpp>
#include <sgl/Physics3d.hpp>
#include <sgl/scene/Components.hpp>

#include <sgl/engine/Animator.hpp>
#include <sgl/engine/AudioSystem.hpp>
#include <sgl/engine/ParticleSystem.hpp>
#include <sgl/engine/PhysicsSystem.hpp>
#include <sgl/engine/RenderComponents.hpp>
#include <sgl/engine/UiSystem.hpp>

namespace sgl::scene {

void RegisterSceneMeta(flecs::world& world) {
    // Werte- und Komponententypen für Queries/Reflection registrieren.
    world.component<vec3>()
        .member<float>("x")
        .member<float>("y")
        .member<float>("z");
    world.component<quat>()
        .member<float>("w")
        .member<float>("x")
        .member<float>("y")
        .member<float>("z");
    world.component<Color>()
        .member<u8>("r")
        .member<u8>("g")
        .member<u8>("b")
        .member<u8>("a");

    world.component<Tag>();
    world.component<SceneEntity>();
    world.component<Transform>()
        .member<vec3>("position")
        .member<quat>("rotation")
        .member<vec3>("scale");

    world.component<engine::Camera>();
    world.component<engine::Light>();
    world.component<engine::SpriteRenderer>();
    world.component<engine::MeshRenderer>();
    world.component<engine::Text2d>();
    world.component<engine::Rigidbody2d>();
    world.component<engine::Collider2d>();
    world.component<engine::Rigidbody3d>();
    world.component<engine::Collider3d>();
    world.component<engine::AudioSource>();
    world.component<engine::AudioListenerComponent>();
    world.component<engine::ParticleEmitter>();
    world.component<engine::UiElement>();
    world.component<engine::Animator>();

    world.component<Aabb2d>();
    world.component<Aabb3d>();
    world.component<Motion2d>();
    world.component<Motion3d>();
    world.component<Camera3d>();
    world.component<Camera2d>();
}

}  // namespace sgl::scene
