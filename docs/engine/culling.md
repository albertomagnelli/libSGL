# Culling-Tuning

## Pfade

- **CPU-Culling:** `CullCpu` projiziert Instanz-AABBs gegen das Frustum. Gut für
  kleine Szenen, kein Compute-Shader, keine SSBO-Indirektion.
- **GPU-Culling:** Compute-Shader + SSBO/Draw-Indirect. Lohnt sich erst bei
  vielen Instanzen, weil Dispatch, Barriers und Readback dazukommen.

## Heuristik

`Render3dSettings`:

```cpp
bool gpuCulling = true;
u32  gpuCullingThreshold = 1000; // 0 = immer GPU, wenn gpuCulling aktiv
```

`RenderFrame` aktiviert den GPU-Pfad nur, wenn:

```cpp
gpuCulling && frustumCulling &&
(gpuCullingThreshold == 0 || instanzzahl >= gpuCullingThreshold)
```

Damit bleiben kleine Szenen (HUD, Prototypen, Beispiele) im günstigeren
CPU-Pfad; große Szenen bekommen GPU-Culling. Der Schwellwert ist bewusst
konfigurierbar, weil die Kosten stark von Treiber/GPU abhängen.

## Messen

`GetLastRender3dStats()` liefert `instances`, `visible`, `culled`, `drawCalls`,
`gpuCulling` und `stateChanges`.

Benchmark (CPU- und GPU-Pfad, je 30 Frames nach 3 Warmup-Frames):

```bash
./build/examples/3d/sgl_example_3d_scratch --benchmark 2000 --csv /tmp/cull.csv
```

CSV-Spalten:

```
mode,frames,instances,visible,culled,drawCalls,gpuTimeMs,stateChanges
```

`mode` ist `cpu` oder `gpu`. Ohne `--csv` landen dieselben Werte auf stdout.
Die Kamera schaut aus (0, 35, 70) auf ein quadratisches Instanzraster; bei
kleinen Instanzzahlen kann `culled=0` sein, weil alles im Frustum liegt.

Beispiel (2000 Instanzen, Release):

```
cpu,30,2000,1984,16,1,0.091,12
gpu,30,2000,1984,16,1,0.095,15
```

Die Zahlen sind stark GPU-/Treiberabhängig; der Benchmark ist als
Vergleichswerkzeug gedacht, nicht als harte Schwelle.
