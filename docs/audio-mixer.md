# sgl · AudioMixer

Bus-Lautstärken, Musik-Crossfade, Voice-Limits und räumliche Mischung. Alles
rechnet auf der CPU und funktioniert auch ohne Audiogerät; nur die eigentliche
Wiedergabe braucht ein Gerät.

## Busse

```cpp
sgl::AudioMixer& mixer = sgl::GetAudioMixer();
mixer.setVolume(sgl::AudioBus::Master, 0.9f);
mixer.setVolume(sgl::AudioBus::Music, 0.7f);
mixer.setVolume(sgl::AudioBus::Sfx, 0.85f);

mixer.apply(sound, sgl::AudioBus::Sfx);       // absolute Lautstärke
mixer.apply(sound, sgl::AudioBus::Ui, 0.5f);  // Basiswert * Bus
```

Busse: `Master`, `Music`, `Sfx`, `Voice`, `Ui`. `Master` multipliziert alle
anderen Busse.

Speichern/Laden:

```cpp
mixer.saveToFile("audio.cfg");
mixer.loadFromFile("audio.cfg");
```

Format: eine Zeile pro Bus, z. B. `music=0.7`.

## Musik-Crossfade

```cpp
sgl::MusicCrossfade music;
music.setBaseVolume(0.8f);

if (!music.crossfadeTo("assets/level2.ogg", 2.0f)) {
    // Datei nicht ladbar
}

void update(const f32 deltaSeconds) {
    music.update(deltaSeconds);
    // music.getProgress(), music.isFading(), music.isPlaying()
}
```

- Zwei `Music`-Instanzen (aktuell und eingehend)
- Lineare Blende mit Smoothstep
- `stop(seconds)` blendet aus
- Bus-Lautstärke wird bei jedem `update()` neu angewandt

## Voice-Pool

```cpp
sgl::SoundPool pool(16);
pool.play(explosion, 10);   // hohe Priorität
pool.play(coin, 1);         // niedrige Priorität

pool.update();              // beendete Stimmen freigeben
```

Ist der Pool voll, wird die Stimme mit der niedrigsten Priorität verdrängt.
Bei gleicher Priorität gewinnt die neuere Stimme gegen die älteste.

## Räumliches Audio

```cpp
sgl::AudioListener listener;
listener.position = cameraPosition;
listener.forward = cameraForward;
listener.up = cameraUp;
listener.velocity = cameraVelocity;

sgl::AudioEmitter emitter;
emitter.position = soundPosition;
emitter.velocity = soundVelocity;

const sgl::SpatialMix mix = sgl::ComputeSpatialMix(listener, emitter);
sgl::ApplySpatialMix(sound, mix);
```

`SpatialMix` enthält:

| Feld | Bedeutung |
|---|---|
| `volume` | Distanz-/Rolloff-Lautstärke |
| `pan` | -1 links … +1 rechts |
| `pitch` | Doppler-Faktor |
| `distance` | Entfernung |

Einstellungen: `minDistance`, `maxDistance`, `rolloff`, `dopplerFactor`,
`speedOfSound`, `maxPan`.

## Beispiel

`examples/audio/audio_mixer.cpp`

- setzt Bus-Lautstärken
- blendet `country.mp3` nach `target.ogg`
- platziert `sound.wav` auf einer Kreisbahn um den Listener
- zeigt Distanz, Gain, Pan, Pitch, Crossfade-Fortschritt und Pool-Auslastung
- `--seconds N` begrenzt die Laufzeit
