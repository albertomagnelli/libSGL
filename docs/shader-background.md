# Shader-Hintergrund

`sgl::ShaderBackground` zeichnet einen frei definierten Fragment-Shader als
Vollbild-Hintergrund. Der Vertex-Shader wird automatisch als Vollbild-Dreieck
erzeugt; es gibt keine zusätzliche Geometrie und keinen zweiten Shader.

```cpp
#include <sgl/ShaderBackground.hpp>

sgl::ShaderBackground background;
background.createFromSource(R"(
in vec2 vUv;
out vec4 fragColor;

uniform vec2 uResolution;
uniform float uTime;

void main() {
    vec2 p = (vUv - 0.5) * vec2(uResolution.x / uResolution.y, 1.0);
    fragColor = vec4(0.5 + 0.5 * cos(uTime + p.x * 8.0), 0.3, 0.8, 1.0);
}
)");

// Direkt in das aktuell gebundene Framebuffer zeichnen.
background.setHdrOutput(false);
background.draw(width, height);
```

## Shader-Schnittstelle

Der automatisch erzeugte Vertex-Shader stellt bereit:

```glsl
in vec2 vUv;    // 0..1, Ursprung unten links
```

Die Fragment-Stufe muss `fragColor` schreiben:

```glsl
out vec4 fragColor;
```

`ShaderBackground` setzt folgende Uniforms, sofern sie im Shader deklariert
sind:

| Uniform | Typ | Bedeutung |
|---|---|---|
| `uResolution` | `vec2` | Zielgröße in Pixeln |
| `uTime` | `float` | Zeit in Sekunden |
| `uFrame` | `int` | Framezähler |
| `uHdrOutput` | `float` | `1` = lineare HDR-Ausgabe, `0` = fertige LDR-Farben |

Nicht deklarierte Uniforms werden von `sgl::Shader` still ignoriert. Eigene
Uniforms setzt man vor dem Zeichnen:

```cpp
background.shader().setUniform("uTint", sgl::vec3(0.2f, 0.6f, 1.0f));
background.shader().setTexture("uNoise", texture, 0);
```

## Erzeugen und Laden

```cpp
sgl::ShaderBackground background;

// Aus einem String.
background.createFromSource(fragmentSource);

// Aus einer Datei. Endung .frag oder ein einzelner Fragment-Abschnitt.
sgl::ShaderSourceOptions options;
options.includePaths = {"assets/shaders"};
options.defines = {{"QUALITY", "2"}};
background.createFromFile("assets/shaders/aurora.frag", options);
```

`createFromSource()` und `createFromFile()` liefern `false` und beschreiben den
Fehler über `getLastError()`, wenn der Shader nicht kompiliert oder gelinkt
werden kann. Eine bereits vorhandene Fassung bleibt in diesem Fall aktiv.

### Hot-Reload

```cpp
if (sgl::IsKeyPressed(sgl::Key::R)) {
    if (!background.reload()) {
        // background.getLastError() enthält den Compilerfehler;
        // die alte Fassung läuft weiter.
    }
}
```

`reload()` liest die gespeicherten Stufen erneut ein. Bei Dateien wird die
Datei neu geladen, bei Strings der ursprüngliche Quelltext erneut aufgebaut.

## Zeichnen

```cpp
// Zeit = sgl::GetTime(), interner Framezähler.
background.draw(width, height);

// Explizite Zeit- und Frameangabe, z. B. für Pause oder Tests.
background.draw(width, height, timeSeconds, frame);
```

Gezeichnet wird in das aktuell gebundene Framebuffer und den aktuellen
Viewport. Tiefentest, Tiefenschreiben, Blending und Culling sind während des
Draws aus. Programm, VAO und die betroffenen Zustände werden anschließend
wiederhergestellt.

## Integration in Render3d

Der Hintergrund kann wie ein Himmel vor der Szene in das HDR-Ziel gezeichnet
werden. `SkyDome` und `Skybox` haben Vorrang, falls zusätzlich gesetzt.

```cpp
sgl::ShaderBackground background;
background.createFromFile("assets/shaders/aurora.frag");
background.setHdrOutput(true); // lineare HDR-Ausgabe

sgl::Render3dSettings settings;
settings.shaderBackground = &background;

sgl::BeginRender3d(&batch, settings);
sgl::EndRender3d();
```

Der Hintergrund wird vor der Geometrie gezeichnet und zusammen mit der Szene
tonemappt. `PostPipeline` (Bloom, Vignette, CRT) wirkt damit ebenfalls auf den
Hintergrund. Ein Frame mit ausschließlich einem gültigen Hintergrund rendert
auch ohne 3D-Batches.

## Integration in FrameGraph

```cpp
graph.setShaderBackground(&background);
```

Der Zeiger bleibt über Frames erhalten und wird von `setSettings()` nicht
überschrieben. Das ist wichtig, wenn der `RenderSystem` pro Frame seine eigenen
`Render3dSettings` einreicht. Zum Entfernen:

```cpp
graph.setShaderBackground(nullptr);
```

## HDR und LDR

- `setHdrOutput(true)` (Default): Der Shader liefert lineare HDR-Farben. Bei
  Nutzung über `Render3d` übernimmt die Pipeline Tonemapping und sRGB-Ausgabe.
- `setHdrOutput(false)`: Der Shader liefert fertige LDR-/sRGB-Farben für die
  direkte Ausgabe ins Fenster.

Der Wert steht im Shader als `uHdrOutput` zur Verfügung. So kann derselbe
Shader beide Wege bedienen:

```glsl
if (uHdrOutput > 0.5) {
    fragColor = vec4(linearColor * exposure, 1.0);
} else {
    fragColor = vec4(pow(clamp(linearColor, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
}
```

## Version und Includes

`Shader` injiziert standardmäßig `#version 460 core`, wenn der Quelltext keine
eigene `#version`-Zeile enthält. Der automatisch erzeugte Vertex-Shader nutzt
dieselbe Version. Wenn die Fragment-Datei eine eigene Version angibt, muss
`ShaderSourceOptions::version` dazu passen:

```cpp
sgl::ShaderSourceOptions options;
options.version = 330;
background.createFromFile("assets/background.frag", options);
```

`#include` wird über `ShaderSourceOptions::includePaths` und den Pfad der
Shader-Datei aufgelöst.

## Beispiel

`examples/game/shader_background_demo.cpp` zeigt einen animierten
Aurora-Hintergrund aus `examples/game/resources/shaders/aurora.frag`:

- `R` lädt den Shader zur Laufzeit neu.
- `Space` pausiert die Animation.
- `H` blendet das HUD aus.
- `Esc` beendet das Programm.

Der Beispiel-Shader nutzt Domain-Warping, Fbm-Rauschen, Sterne, Vignette und
Filmkorn und kann direkt im Editor bearbeitet werden.

## Tests

`tests/test_shader_background.cpp` prüft unter anderem:

- ungültiger Quelltext wird sauber abgelehnt,
- `vUv`, `uResolution`, `uTime` und `uFrame` kommen korrekt an,
- der Hintergrund rendert über `Render3dSettings::shaderBackground`,
- `FrameGraph::setShaderBackground()` überlebt `setSettings()`,
- ein fehlerhaftes `reload()` lässt die alte Fassung aktiv.
