#include <sgl/engine/Animator.hpp>

#include <algorithm>
#include <cmath>

#include <glm/gtc/quaternion.hpp>

namespace sgl::engine {
namespace {

void KeyRange(const AnimationSampler& sampler, const f32 time, u32& first, u32& second,
              f32& blend) {
    const u32 count = sampler.getKeyCount();
    first = 0;
    second = 0;
    blend = 0.0f;
    if (count == 0) return;
    if (count == 1 || time <= sampler.input.front()) return;
    if (time >= sampler.input.back()) {
        first = count - 1;
        second = first;
        return;
    }

    const auto upper = std::upper_bound(sampler.input.begin(), sampler.input.end(), time);
    second = static_cast<u32>(std::distance(sampler.input.begin(), upper));
    first = second - 1;

    const f32 span = sampler.input[second] - sampler.input[first];
    blend = span > 1e-6f ? (time - sampler.input[first]) / span : 0.0f;

    if (sampler.interpolation == AnimationInterpolation::Step) blend = 0.0f;
}

vec3 SampleVec3(const AnimationSampler& sampler, const f32 time) {
    u32 first = 0;
    u32 second = 0;
    f32 blend = 0.0f;
    KeyRange(sampler, time, first, second, blend);
    if (sampler.getKeyCount() == 0) return vec3(0.0f);
    return glm::mix(sampler.getVec3(first), sampler.getVec3(second), blend);
}

quat SampleQuat(const AnimationSampler& sampler, const f32 time) {
    u32 first = 0;
    u32 second = 0;
    f32 blend = 0.0f;
    KeyRange(sampler, time, first, second, blend);
    if (sampler.getKeyCount() == 0) return quat(1.0f, 0.0f, 0.0f, 0.0f);
    return glm::slerp(sampler.getQuat(first), sampler.getQuat(second), blend);
}

}  // namespace

void Animator::play(const i32 index) {
    if (index < 0 || static_cast<std::size_t>(index) >= clips.size()) return;
    current = index;
    time = 0.0f;
}

void Animator::update(const f32 dt) {
    const ModelAnimation* clip = getCurrentClip();
    if (clip == nullptr || speed == 0.0f) return;

    const f32 duration = clip->getDuration();
    if (duration <= 0.0f) {
        time = 0.0f;
        return;
    }

    time += dt * speed;
    if (loop) {
        time = std::fmod(time, duration);
        if (time < 0.0f) time += duration;
    } else {
        time = std::clamp(time, 0.0f, duration);
    }
}

void Animator::apply(scene::Scene& scene, const std::span<const ecs::Entity> nodes) const {
    const ModelAnimation* clip = getCurrentClip();
    if (clip == nullptr) return;

    const f32 sampleTime = std::clamp(time, 0.0f, clip->getDuration());

    for (const AnimationChannel& channel : clip->getChannels()) {
        if (channel.node < 0) continue;
        const std::size_t nodeIndex = static_cast<std::size_t>(channel.node);
        if (nodeIndex >= nodes.size()) continue;

        const ecs::Entity entity = nodes[nodeIndex];
        if (!scene.registry.alive(entity)) continue;
        ecs::Transform* transform = scene.registry.tryGet<ecs::Transform>(entity);
        if (transform == nullptr) continue;

        if (channel.sampler < 0 ||
            static_cast<std::size_t>(channel.sampler) >= clip->getSamplers().size()) {
            continue;
        }
        const AnimationSampler& sampler =
            clip->getSamplers()[static_cast<std::size_t>(channel.sampler)];

        switch (channel.path) {
        case AnimationPath::Translation:
            transform->position = SampleVec3(sampler, sampleTime);
            break;
        case AnimationPath::Rotation:
            transform->rotation = SampleQuat(sampler, sampleTime);
            break;
        case AnimationPath::Scale:
            transform->scale = SampleVec3(sampler, sampleTime);
            break;
        case AnimationPath::Weights:
            continue;
        }

        transform->dirty = true;
    }
}

const ModelAnimation* Animator::getCurrentClip() const {
    if (current < 0 || static_cast<std::size_t>(current) >= clips.size()) return nullptr;
    const ModelAnimation& clip = clips[static_cast<std::size_t>(current)];
    return clip.isValid() ? &clip : nullptr;
}

bool Animator::isPlaying() const {
    const ModelAnimation* clip = getCurrentClip();
    if (clip == nullptr) return false;
    return loop || time < clip->getDuration();
}

}  // namespace sgl::engine
