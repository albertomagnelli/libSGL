#pragma once

// ─────────────────────────────────────────────────────────────────────────────
// sgl · engine
//
// ECS, Scene, Systeme, FrameGraph, Rendering/Physik/Audio/Input/UI auf
// Entity-Basis. Setzt graphics voraus.
// ─────────────────────────────────────────────────────────────────────────────

#include "sgl/graphics.hpp"

#include "sgl/Physics2d.hpp"
#include "sgl/Physics3d.hpp"

#include "sgl/ecs/Components.hpp"
#include "sgl/ecs/Entity.hpp"
#include "sgl/ecs/Registry.hpp"
#include "sgl/ecs/TransformSystem.hpp"

#include "sgl/scene/Scene.hpp"

#include "sgl/engine/Animator.hpp"
#include "sgl/engine/EventBus.hpp"
#include "sgl/engine/Atlas.hpp"
#include "sgl/engine/AudioSystem.hpp"
#include "sgl/engine/FrameGraph.hpp"
#include "sgl/engine/InputMap.hpp"
#include "sgl/engine/ParticleSystem.hpp"
#include "sgl/engine/PhysicsSystem.hpp"
#include "sgl/engine/Prefab.hpp"
#include "sgl/engine/RenderComponents.hpp"
#include "sgl/engine/RenderQueue.hpp"
#include "sgl/engine/RenderSort.hpp"
#include "sgl/engine/RenderSystem.hpp"
#include "sgl/engine/SceneSerializer.hpp"
#include "sgl/engine/System.hpp"
#include "sgl/engine/TilemapCollider.hpp"
#include "sgl/engine/UiSystem.hpp"

// Kurzaliase fuer den taeglichen Spielcode. Engine-Komponenten bleiben in
// sgl::engine, weil dort Camera/Light mit bestehenden Typen kollidieren koennten.
namespace sgl {
using ecs::Entity;
using ecs::Name;
using ecs::Tag;
using ecs::Transform;
using scene::Scene;
}  // namespace sgl
