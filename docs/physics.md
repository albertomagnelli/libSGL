# sgl · Physics2d / Physics3d / DebugDraw

Leichtgewichtige Kollisions- und Bewegungsbasis. Kein vollständiger
Rigid-Body-Solver – dafür direkt verständlich, header-only und ohne
OpenGL-Bindung.

## Konventionen

- **2D:** `x` nach rechts, `y` nach unten (wie `Render2d`). Schwerkraft zeigt
  üblicherweise nach `+Y`.
- **3D:** `x` nach rechts, `y` nach oben, `z` nach hinten (wie `Render3d`).
  Schwerkraft zeigt üblicherweise nach `-Y`.
- Einheiten sind frei wählbar; Pixel, Meter oder Spielunits funktionieren.

## Physics2d

```cpp
sgl::Aabb2d player = sgl::Aabb2d::FromCenter({200, 100}, {22, 22});
sgl::Motion2d motion;
motion.velocity.x = 260.0f;

std::vector<sgl::Aabb2d> colliders = {
    sgl::Aabb2d::FromCenter({640, 690}, {620, 30}),
    sgl::Aabb2d::FromCenter({300, 560}, {120, 16}),
};

sgl::ApplyGravity(motion, {0, 1800}, delta);
const sgl::MoveResult2d result =
    sgl::MoveAndSlide(player, motion, delta, colliders);

if (result.grounded && jumpPressed) {
    motion.velocity.y = -700.0f;
}
```

Enthalten:

- `Aabb2d`, `Circle2d`, `Segment2d`, `Ray2d`
- `Contains`, `Overlaps`
- `Raycast` gegen AABB und Kreis
- `SweptAabb`, `MoveAndSlide`, `ApplyGravity`
- `Motion2d` mit `restitution`, `friction`, `gravityScale`

## Physics3d

```cpp
sgl::Aabb3d player = sgl::Aabb3d::FromCenter({0, 2, 0}, {0.4f, 0.9f, 0.4f});
sgl::Motion3d motion;
sgl::ApplyGravity(motion, {0, -9.81f, 0}, delta);

const sgl::MoveResult3d result =
    sgl::MoveAndSlide(player, motion, delta, colliders3d);
```

Enthalten:

- `Aabb3d`, `Sphere3d`, `Capsule3d`, `Ray3d`, `Plane3d`
- `ClosestPointOnSegment`, `ClosestPointOnAabb`, `SegmentSegmentDistanceSquared`
- `Contains`, `Overlaps` für AABB/Sphere/Capsule
- `Raycast` gegen AABB, Sphere, Plane und Capsule
- `SweptAabb`, `MoveAndSlide`, `ApplyGravity`

## DebugDraw

Die Debug-Funktionen zeichnen in den aktuell aktiven Batch.

```cpp
sgl::BeginBatch2d(&batch);
sgl::DrawDebugAabb(player, sgl::GREEN, 2.0f);
sgl::DrawDebugCircle({player.center(), 24.0f}, sgl::YELLOW);
sgl::DrawDebugAxes({0, 0}, 64.0f);
sgl::EndBatch2d();
```

3D:

```cpp
sgl::BeginBatch3d(&batch);
sgl::DrawDebugAabb(aabb, sgl::GREEN);
sgl::DrawDebugSphere(sphere, sgl::YELLOW);
sgl::DrawDebugCapsule(capsule, sgl::RED);
sgl::DrawDebugFrustum(viewProjection, sgl::BLUE);
sgl::EndBatch3d();
```

3D-Debuglinien werden als dünne Boxen über `DrawCube` gezeichnet und nehmen
daher an der normalen Szenenbeleuchtung teil.

## Beispiel

- `examples/game/physics_playground.cpp`
  - 2D-Plattform mit AABB-Spieler
  - Schwerkraft, Sprung, Move-and-Slide
  - Collider- und Geschwindigkeitsanzeige über DebugDraw
