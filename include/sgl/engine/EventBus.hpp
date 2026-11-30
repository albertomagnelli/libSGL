#pragma once

// Kompatibilitaets-Header: EventBus liegt in der Core-Schicht, damit Scene ihn
// ohne Abhaengigkeit auf die Engine-Schicht einbetten kann.
#include "sgl/EventBus.hpp"

namespace sgl::engine {
using EventBus = ::sgl::EventBus;
using CollisionEnter = ::sgl::CollisionEnter;
using CollisionExit = ::sgl::CollisionExit;
using TriggerEnter = ::sgl::TriggerEnter;
using TriggerExit = ::sgl::TriggerExit;
using SceneLoaded = ::sgl::SceneLoaded;
}  // namespace sgl::engine
