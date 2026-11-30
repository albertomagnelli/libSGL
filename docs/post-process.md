# sgl · Post-Processing

`PostPipeline` verarbeitet ein lineares HDR-Bild zu einem fertigen Frame:
Tonemapping, Bloom, Vignette und CRT. Die Pipeline zeichnet in den aktuell
gebundenen Draw-Framebuffer und den aktuellen Viewport.

## Verwendung

```cpp
sgl::PostProcessSettings post;
post.toneMap = sgl::ToneMapMode::Aces;
post.exposure = 1.2f;
post.bloom.enabled = true;
post.bloom.threshold = 1.0f;
post.bloom.intensity = 0.6f;
post.vignette.intensity = 0.35f;
post.crt.scanlines = 0.15f;
post.crt.curvature = 0.0f;

sgl::PostPipeline pipeline;

// Szene in ein HDR-Ziel rendern
sgl::Framebuffer target(width, height, {.isDepth = true, .isHdr = true});
target.bind();
target.setViewport();
// ... zeichnen ...

// Pipeline auf den Default-Framebuffer anwenden
sgl::Framebuffer::BindDefault();
glViewport(0, 0, width, height);
pipeline.apply(target.getColorTexture(0), post);
```

`apply()` erwartet eine Textur-ID und die Quellgröße:

```cpp
pipeline.apply(textureId, width, height, post);
// oder
pipeline.apply(target.getColorTexture(0), post);
```

## Effekte

| Effekt | Einstellungen |
|---|---|
| Tonemapping | `ToneMapMode::None`, `Reinhard`, `Aces` |
| Exposure | `exposure` |
| Bloom | `threshold`, `softKnee`, `intensity`, `radius`, `iterations` |
| Vignette | `intensity`, `smoothness` |
| CRT | `scanlines`, `curvature` |
| Ausgabe | `outputSrgb` |

## Zwischenziele

- Zwei Ping-Pong-Ziele für Bloom in halber Auflösung
- Bevorzugt `RGBA16F`, Fallback auf `RGBA8`
- Werden bei Größenänderungen automatisch neu angelegt
- Pro GL-Kontext getrennt; `reset()` gibt sie explizit frei

## Integration in Render3d

```cpp
sgl::Render3dSettings settings;
settings.usePostProcess = true;
settings.postProcess = post;

sgl::BeginRender3d(&batch, settings);
sgl::EndRender3d();
```

Damit ersetzt die Pipeline den eingebauten Tonemap-Pass. Ohne
`usePostProcess` bleibt der bisherige Pfad unverändert.

## Statistik

```cpp
const sgl::PostProcessStats& stats = pipeline.getStats();
// stats.passes, stats.drawCalls, stats.bloomSteps, stats.hdr, stats.gpuTimeMs
```

## Beispiel

`examples/game/post_process_demo.cpp`

- 3D-Szene mit schattenwerfenden Primitiven
- `P` Pipeline an/aus
- `B`/`V`/`C` Bloom, Vignette, CRT
- `T` Tonemapping, `+`/`-` Exposure, `F` Forward/Deferred
- `F3` Stats-Overlay
- `--frames N` für den automatischen Testlauf
