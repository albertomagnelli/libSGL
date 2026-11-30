#include <catch_amalgamated.hpp>

#include <array>

#include <glm/gtc/constants.hpp>

#include <sgl/engine/Animator.hpp>

using namespace sgl;
using namespace sgl::ecs;
using namespace sgl::engine;
using sgl::scene::Scene;

namespace {

ModelAnimation MakeTranslationClip() {
    AnimationSampler sampler;
    sampler.input = {0.0f, 1.0f};
    sampler.output = {0.0f, 0.0f, 0.0f, 10.0f, 0.0f, 0.0f};
    sampler.components = 3;
    sampler.valuesPerKey = 1;
    sampler.interpolation = AnimationInterpolation::Linear;

    AnimationChannel channel;
    channel.node = 0;
    channel.path = AnimationPath::Translation;
    channel.sampler = 0;

    ModelAnimation clip;
    clip.setName("move");
    clip.setDuration(1.0f);
    clip.setSamplers({sampler});
    clip.setChannels({channel});
    return clip;
}

ModelAnimation MakeRotationClip() {
    AnimationSampler sampler;
    sampler.input = {0.0f, 1.0f};
    // getQuat: (w, x, y, z) = (component 3, 0, 1, 2)
    sampler.output = {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.70710678f, 0.0f, 0.70710678f};
    sampler.components = 4;
    sampler.valuesPerKey = 1;

    AnimationChannel channel;
    channel.node = 0;
    channel.path = AnimationPath::Rotation;
    channel.sampler = 0;

    ModelAnimation clip;
    clip.setName("turn");
    clip.setDuration(1.0f);
    clip.setSamplers({sampler});
    clip.setChannels({channel});
    return clip;
}

}  // namespace

TEST_CASE("Animator interpoliert Translation linear", "[engine][animator]") {
    Scene scene;
    const Entity node = scene.createEntity("Node");
    scene.registry.emplace<Transform>(node);

    Animator animator;
    animator.clips.push_back(MakeTranslationClip());
    animator.play(0);
    REQUIRE(animator.getCurrentClip() != nullptr);
    REQUIRE(animator.isPlaying());

    animator.update(0.5f);
    const std::array<Entity, 1> nodes{node};
    animator.apply(scene, nodes);

    REQUIRE(scene.registry.get<Transform>(node).position == vec3(5.0f, 0.0f, 0.0f));
}

TEST_CASE("Animator interpoliert Rotation mit slerp", "[engine][animator]") {
    Scene scene;
    const Entity node = scene.createEntity("Node");
    scene.registry.emplace<Transform>(node);

    Animator animator;
    animator.clips.push_back(MakeRotationClip());
    animator.play(0);
    animator.update(0.5f);

    const std::array<Entity, 1> nodes{node};
    animator.apply(scene, nodes);

    const vec3 rotated = scene.registry.get<Transform>(node).rotation * vec3(0.0f, 0.0f, 1.0f);
    REQUIRE(rotated.x == Catch::Approx(0.70710678f).margin(1e-4f));
    REQUIRE(rotated.z == Catch::Approx(0.70710678f).margin(1e-4f));
}

TEST_CASE("Animator respektiert Step-Interpolation", "[engine][animator]") {
    Scene scene;
    const Entity node = scene.createEntity("Node");
    scene.registry.emplace<Transform>(node);

    ModelAnimation clip = MakeTranslationClip();
    clip.getSamplers()[0].interpolation = AnimationInterpolation::Step;

    Animator animator;
    animator.clips.push_back(std::move(clip));
    animator.play(0);
    animator.update(0.75f);

    const std::array<Entity, 1> nodes{node};
    animator.apply(scene, nodes);

    REQUIRE(scene.registry.get<Transform>(node).position == vec3(0.0f));
}

TEST_CASE("Animator loopt und beachtet speed", "[engine][animator]") {
    Animator animator;
    animator.clips.push_back(MakeTranslationClip());
    animator.play(0);
    animator.speed = 2.0f;

    animator.update(0.75f); // 1.5s -> 0.5s nach Loop
    REQUIRE(animator.time == Catch::Approx(0.5f));

    animator.loop = false;
    animator.time = 0.0f;
    animator.update(10.0f);
    REQUIRE(animator.time == Catch::Approx(1.0f));
    REQUIRE_FALSE(animator.isPlaying());
}

TEST_CASE("Animator ignoriert ungueltige Clips und Nodes", "[engine][animator]") {
    Scene scene;
    const Entity node = scene.createEntity("Node");
    scene.registry.emplace<Transform>(node);

    Animator animator;
    animator.play(3);
    REQUIRE(animator.getCurrentClip() == nullptr);
    animator.update(1.0f); // kein Clip -> No-op

    animator.clips.push_back(MakeTranslationClip());
    animator.play(0);

    const std::array<Entity, 1> nodes{node};
    AnimationChannel channel;
    channel.node = 99;
    channel.path = AnimationPath::Translation;
    channel.sampler = 0;
    animator.clips[0].setChannels({channel});

    animator.update(0.5f);
    animator.apply(scene, nodes);
    REQUIRE(scene.registry.get<Transform>(node).position == vec3(0.0f));
}
