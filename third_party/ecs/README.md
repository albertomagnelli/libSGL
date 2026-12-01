# flecs

Vendored **flecs v4.2.0** (amalgamated `flecs.c` + `flecs.h`).

- Upstream: https://github.com/SanderMertens/flecs
- License: MIT (see `LICENSE`)
- Build: `flecs.c` wird als Third-Party-C-Quelle in `sgl` kompiliert.
- Addons (siehe `SGL_FLECS_DEFINITIONS` in `CMakeLists.txt`):
  `FLECS_CUSTOM_BUILD`, `FLECS_CPP`, `FLECS_LOG`, `FLECS_OS_API_IMPL`,
  `FLECS_CACHED_QUERIES`, `FLECS_QUERY_PLANS`, `FLECS_META`, `FLECS_JSON`,
  `FLECS_MULTI_WORLD`, `FLECS_PIPELINE`, `FLECS_SYSTEM`.
- `FLECS_PREFAB` ist bewusst deaktiviert; Prefabs wurden aus libSGL entfernt.
