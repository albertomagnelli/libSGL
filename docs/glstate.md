# sgl · GLState

`GLState` ist ein zentraler Cache für häufige OpenGL-Zustände. Die sgl-Renderer
setzen Capabilities, Blend-/Depth-Zustand, Viewport, Programm und VAO nur noch
über diesen Cache. Redundante Aufrufe werden unterdrückt und gezählt.

## Verwendung

```cpp
sgl::GLState& state = sgl::GetGLState();

state.setCapability(GL_BLEND, true);
state.setBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
state.setDepthFunc(GL_LEQUAL);
state.setDepthMask(true);
state.setViewport(0, 0, width, height);
state.useProgram(program);
state.bindVertexArray(vao);
```

## Wichtige Regel

Der Cache geht davon aus, dass der GL-Zustand ausschließlich über `GLState`
bzw. die sgl-Renderer geändert wird. Nach direktem GL-Code muss der Cache
verworfen werden:

```cpp
glEnable(GL_BLEND);          // direkt am Cache vorbei
sgl::GetGLState().invalidate();
```

`invalidate()` markiert alle Einträge als unbekannt. Der nächste Set-Aufruf
wird dann sicher ausgeführt.

## Kontext und Thread

GL-Zustand gehört zu einem Kontext und einem Thread. `GetGLState()` liefert
deshalb pro Thread einen eigenen Cache. Nach einem Kontextwechsel
`invalidate()` aufrufen.

## API

| Methode | Wirkung |
|---|---|
| `enable` / `disable` / `setCapability` | Capabilities mit Cache |
| `isEnabled` | gecachter Zustand |
| `queryCapability` | fragt `glIsEnabled` ab und aktualisiert den Cache |
| `setBlendFunc` | Blend-Faktoren |
| `setDepthFunc` / `setDepthMask` | Tiefenvergleich/-schreiben |
| `setCullFace` | Cull-Modus (Aktivierung über `setCapability`) |
| `setViewport` | Viewport |
| `useProgram` | Programm |
| `bindVertexArray` | VAO |
| `bindBuffer` | Buffer (ohne Cache, zählt aber) |
| `bindTexture` / `setActiveTexture` | klassische Textureinheit |
| `invalidate` | Cache verwerfen |
| `getStats` / `resetStats` | Zähler |

## Statistik

```cpp
const sgl::GLStateStats& stats = sgl::GetGLState().getStats();
// stats.stateChanges     tatsächliche GL-Aufrufe
// stats.redundantCalls   unterdrückte Aufrufe
// stats.programSwitches
// stats.vertexArraySwitches
// stats.textureBinds
```

Die Renderer übernehmen daraus die State-Zähler in ihre eigenen Stats, siehe
[docs/render-stats.md](render-stats.md).
