# 3D-Beispiele

## `sgl_example_3d_shadow`

Minimalbeispiel: flacher Boden, ein Würfel und ein einfaches Schattenlicht.
Praktisch zum Prüfen von Schatten, Kamera und Grundbeleuchtung.

```bash
./build/examples/3d/sgl_example_3d_shadow
./build/examples/3d/sgl_example_3d_shadow --frame /tmp/shadow.png
```

`S` schaltet den Schatten an/aus, `1`/`2`/`3` wechseln Flat/Phong/PBR.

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

## `sgl_example_3d_scratch`

`sgl_example_3d_scratch` zeigt `Batch3d`/`Render3d` mit einer vollständig
prozeduralen Szene: Boden, Hintergrundplatte, 3D-Text aus `Font3d`, Würfel,
Quader, Tetraeder, Kugel, Kegel, Zylinder, Pyramide, Torus und Torusknoten
sowie 16 zusätzliche Lichter.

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
| `+` / `-` | Exposure |
| `Esc` | beenden |

Die Statuszeile zeigt Instanzen, sichtbare/gecullte Objekte, Draw-Calls, die
aktive Lichtanzahl und ob der Bindless-Pfad aktiv ist.

## Bauen

```bash
cmake -S . -B build -G Ninja -DSGL_BUILD_EXAMPLES=ON
cmake --build build
./build/examples/3d/sgl_example_3d_scratch
```
