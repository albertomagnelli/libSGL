# Physik

## Koordinaten und Gravitation

- **2D:** Bildschirmkoordinaten, y wächst nach unten. Schwerkraft zeigt nach
  +Y: `kGravityScreen = {0, 980}`.
- **3D:** Weltskoordinaten, y zeigt nach oben. Schwerkraft zeigt nach -Y:
  `kGravityWorld = {0, -9.81, 0}`.

```cpp
Rigidbody2d body;
body.setVelocity({200, 0});
body.applyImpulse({0, -400});
```

`PhysicsSystem::gravity2d/gravity3d` verwenden diese Konstanten als Defaults.
Die Einheiten sind spielabhängig; 980 ist eine übliche Pixel-pro-Sekunde²-Skala
für 2D.

## Kollisionen und Trigger

`Collider2d/3d::isTrigger` nimmt ein Objekt aus der Auflösung, erzeugt aber
`TriggerEnter`/`TriggerExit` über den `EventBus` der Scene:

```cpp
scene.events.on<CollisionEnter>([](const CollisionEnter& e) { /* ... */ });
```

Eigene Events: `scene.events.on<MyEvent>(...)`, `scene.events.emit(...)`.
