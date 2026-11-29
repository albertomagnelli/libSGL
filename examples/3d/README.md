# 3D-Beispiele

## `sgl_example_3d_shadow`

Minimalbeispiel: flacher Boden, ein Würfel und ein einfaches Schattenlicht.
Praktisch zum Prüfen von Schatten, Kamera und Grundbeleuchtung.

```bash
./build/examples/3d/sgl_example_3d_shadow
./build/examples/3d/sgl_example_3d_shadow --frame /tmp/shadow.png
./build/examples/3d/sgl_example_3d_shadow --deferred --msaa 4 --frame /tmp/shadow_msaa.png
```

`S` schaltet den Schatten an/aus, `M` wechselt MSAA 1x/2x/4x/8x und `P`
schaltet zwischen Forward und Deferred. `--msaa 1|2|4|8` und `--deferred`
setzen dasselbe für `--frame`.

## `sgl_example_3d_primitives`

Galerie aller prozeduralen Primitive (Fläche, Würfel, Quader, Tetraeder, Kugel,
Kegel, Zylinder, Pyramide, Torus, Knoten) auf einem Boden mit Schatten. Ohne
Argument werden alle nebeneinander gezeigt, mit Argument nur eines; `--frame`
rendert ein PNG.

```bash
./build/examples/3d/sgl_example_3d_primitives
./build/examples/3d/sgl_example_3d_primitives sphere
./build/examples/3d/sgl_example_3d_primitives all --frame /tmp/primitives.png
```

`1`–`9` und `K` wählen ein Primitiv, `0`/`A` alle, `S` schaltet den Schatten.
`--msaa 4` aktiviert Multisample-Antialiasing für die Ausgabe.

## `sgl_example_3d_point_lights`

Acht farbige Punktlichter in einem Ring beleuchten eine schwebende Kugel und
den Boden. Es gibt bewusst kein Directional Light; jedes Punktlicht wirft
einen Cube-Schatten.

```bash
./build/examples/3d/sgl_example_3d_point_lights
./build/examples/3d/sgl_example_3d_point_lights --frame /tmp/point_lights.png
./build/examples/3d/sgl_example_3d_point_lights --deferred --msaa 4
./build/examples/3d/sgl_example_3d_point_lights --shadow-res 256
./build/examples/3d/sgl_example_3d_point_lights --no-shadows
```

`T` schaltet die Punktlicht-Schatten, `M` MSAA, `P` Forward/Deferred,
`1`/`2`/`3` Flat/Phong/PBR. Die Cube-Maps sind pro Licht 512×512 (per
`--shadow-res` änderbar). Die emissiven Glühbirnen sind mit
`Material::setCastsShadow(false)` vom Schattenwurf ausgenommen, weil sie im
Lichtzentrum liegen.

## `sgl_example_3d_scratch`

`sgl_example_3d_scratch` zeigt `Batch3d`/`Render3d` mit einer vollständig
prozeduralen Szene: Boden, Hintergrundplatte, 3D-Text aus `Font3d`, Würfel,
Quader, Tetraeder, Kugel, Kegel, Zylinder, Pyramide, Torus und Torusknoten
sowie 16 zusätzliche Lichter. Headless:

```bash
./build/examples/3d/sgl_example_3d_scratch --frame /tmp/scratch.png --msaa 4 --deferred
```

## Mehrere Batches pro Frame

`BeginFrame3d`/`SubmitBatch3d`/`EndFrame3d` rendern mehrere Batches in einem
gemeinsamen Frame: eine Tiefe, ein Schattenpass, ein Tonemap. Das Beispiel
`sgl_example_3d_shadow` nutzt das bereits für Boden und Würfel.

```cpp
BeginFrame3d(settings);
SubmitBatch3d(groundBatch);
SubmitBatch3d(cubeBatch);
EndFrame3d();
```

Für 2D genügen aufeinanderfolgende `BeginRender2d`/`EndRender2d`-Aufrufe; jeder
Batch löscht standardmäßig nur die Tiefe und liegt damit über dem vorherigen.
Mit `clearDepth = false` bleibt die vorhandene Tiefe erhalten.

## Steuerung

| Taste | Funktion |
|---|---|
| Maus links ziehen | Kamera orbiten |
| Mausrad | Zoom |
| `1` / `2` / `3` | Flat / Phong / PBR |
| `F` / `D` | Forward / Deferred |
| `S` | Schatten aus / simple / cascaded |
| `C` | CPU-/GPU-Frustumculling |
| `B` | Bindless-Texturen an/aus |
| `M` | MSAA 1x / 2x / 4x / 8x |
| `+` / `-` | Exposure |
| `Esc` | beenden |

Die Statuszeile zeigt Instanzen, sichtbare/gecullte Objekte, Draw-Calls, die
aktive Lichtanzahl, die Samplezahl und ob der Bindless-Pfad aktiv ist.

MSAA gilt für Forward und Deferred. Im Deferred-Pfad wird der G-Buffer
multisample-aufgelöst und pro Sample beleuchtet, damit auch Silhouetten ohne
Halos geglättet werden. Shadow-Maps bleiben bewusst Single-Sample.

## Bauen

```bash
cmake -S . -B build -G Ninja -DSGL_BUILD_EXAMPLES=ON
cmake --build build
./build/examples/3d/sgl_example_3d_scratch
```
