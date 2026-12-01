#pragma once

#include <flecs.h>

namespace sgl::scene {

// Registriert alle Scene-/Engine-Komponenten und deren reflektierbare Member
// für flecs-Meta. Wird vom Scene-Konstruktor aufgerufen.
void RegisterSceneMeta(flecs::world& world);

}  // namespace sgl::scene
