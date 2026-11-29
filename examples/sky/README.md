# Himmel-Beispiele

Beide Beispiele binden einen Himmel über `Render3dSettings` ein. Render3d
zeichnet ihn in das HDR-Ziel, bevor die Szene läuft, und tonemappt ihn
zusammen mit der Geometrie. Das funktioniert in Forward und Deferred (im
Deferred-Pfad lässt der Lighting-Pass die Hintergrundpixel aus).

## `sgl_example_sky_dome`

Prozeduraler Himmel mit Atmosphäre, Sonne/Mond, Sternen und volumetrischen
Wolken. Die Sonnenrichtung dient gleichzeitig als Richtung des Schattenlichts.

```bash
./build/examples/sky/sgl_example_sky_dome
./build/examples/sky/sgl_example_sky_dome --frame /tmp/sky_dome.png
./build/examples/sky/sgl_example_sky_dome --deferred --msaa 4
```

`+`/`-` ändert die Tageszeit, `C` schaltet die Wolken, `S` die Schatten,
`P` Forward/Deferred, `X` MSAA. `--time 17.5` setzt die Startzeit für
`--frame`.

Die Schatten hängen am Sonnenstand: `ShadowSettings::strength` wird mit dem
Tageslicht weich von 1 auf 0 geblendet, beim Sonnenaufgang entsprechend wieder
auf 1. Nachts übernimmt der Mond als eigenes, schattenloses Licht.

## `sgl_example_sky_box`

Cube-Map-Himmel aus `resources/sky` (right/left/…) bzw. `resources/day`
(posx/negx/…).

```bash
./build/examples/sky/sgl_example_sky_box
./build/examples/sky/sgl_example_sky_box --frame /tmp/sky_box.png
```

`1`/`2` wechselt den Skybox-Satz, `P` Forward/Deferred, `X` MSAA.

## API

```cpp
SkyDome sky;
sky.create();
sky.setTimeOfDay(17.5f);

Render3dSettings settings;
settings.skyDome = &sky;          // oder settings.skybox = &box;
BeginFrame3d(settings);
SubmitBatch3d(scene);
EndFrame3d();
```

`hdrOutput` ist standardmäßig `true`; die Klassen liefern dann lineare Werte
und Render3d übernimmt exposure und Tonemap. Mit `setHdrOutput(false)` liefern
sie fertig tonemapptes LDR (für die Nutzung ohne Render3d).

## Assets

`resources/sky` und `resources/day` liegen neben diesem README. Der Pfad wird
im Beispiel über `SGL_SKY_RESOURCES` gesetzt.
