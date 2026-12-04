# sgl · RenderStats, GPU-Timer und Debug-Labels

## Render2dStats

```cpp
sgl::BeginRender2d(&batch);
sgl::EndRender2d();

const sgl::Render2dStats& stats = sgl::GetLastRender2dStats();
```

| Feld | Bedeutung |
|---|---|
| `drawCalls` | tatsächliche GL-Draw-Aufrufe |
| `batches` | gezeichnete Command-Gruppen |
| `commands` | Befehle im `Batch2d` |
| `textureSwitches` | Textur-/Font-Wechsel |
| `stateChanges` | GL-State-Änderungen des Passes |
| `vertices` / `indices` / `triangles` | eingereichte Geometrie |
| `gpuTimeMs` | letzte GPU-Zeit (1–3 Frames verzögert) |
| `shapeCommands` / `lineCommands` / `texturedCommands` / `textCommands` | Kommandos nach Zeichenpfad |
| `shapeBatches` / `lineBatches` / `texturedBatches` / `textBatches` | tatsächliche Draw-Batches nach Zeichenpfad |

## Render3dStats

```cpp
sgl::BeginRender3d(&batch, settings);
sgl::EndRender3d();

const sgl::Render3dStats& stats = sgl::GetLastRender3dStats();
```

Zusätzlich zu den bestehenden Feldern (`instances`, `visible`, `culled`,
`drawCalls`, `lights`, `path`, …):

| Feld | Bedeutung |
|---|---|
| `vertices` / `triangles` | eingereichte Geometrie inkl. Instanzen |
| `batches` | Command-Gruppen |
| `textureSwitches` | Texturbindungen des Frames |
| `stateChanges` | GL-State-Änderungen des Frames |
| `gpuTimeMs` | GPU-Zeit des Frames |

Die 3D-GPU-Zeit ist standardmäßig aktiv (`Render3dSettings::gpuTiming`) und lässt
sich abschalten.

## GpuTimer

```cpp
sgl::GpuTimer timer;

timer.begin();
// ... zeichnen ...
timer.end();

float milliseconds = 0.0f;
if (timer.resolve(milliseconds)) {
    // neues Ergebnis
}
```

- Query-Ring mit vier Slots aus Start-/End-Zeitstempeln (`glQueryCounter`)
- verschachtelbar, kein `glFinish`, kein Render-Thread-Stall
- ohne Query-Unterstützung sind `begin()`/`end()` No-Ops

## Debug-Labels

```cpp
{
    sgl::GpuDebugScope scope("Shadow-Pass");
    // ... zeichnen ...
}

sgl::SetGpuObjectLabel(GL_TEXTURE, texture.getId(), "Boden");
```

Beides ist auf Kontexten ohne `glPushDebugGroup`/`glObjectLabel` (OpenGL < 4.3)
ein No-Op.

## Beispiel

`examples/game/ui_tilemap_demo.cpp`

- `F3` schaltet das Stats-Overlay um
- zeigt Frame-Zeit, 2D-Draw-Calls, Textur-/State-Wechsel, GPU-Zeit und
  `GLStateStats`
- `--stats` aktiviert das Overlay beim automatischen Testlauf
