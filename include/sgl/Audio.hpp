#pragma once
// sgl · Audio (Wave, Sound, Music, AudioStream)
//
// Backend ist miniaudio (eingebettet in third_party/audio, kein externes
// Paket): WAV/FLAC/MP3 direkt, Ogg-Vorbis ueber stb_vorbis, QOA ueber qoa.h
// und XM-Module ueber jar_xm. XM wird als Music vollstaendig nach PCM
// gerendert; Wave/Sound unterstuetzen es nicht.
//
//   Wave    : dekodierte PCM-Daten im Speicher (32 Bit float, verschachtelt)
//   Sound   : kurzer Effekt, mehrere Stimmen gleichzeitig (Standard 8),
//             Daten liegen vollstaendig im Speicher
//   Music   : gestreamt aus der Datei, eine Wiedergabe, mit Position/Seek
//   AudioStream : eigener Datenstrom, den der Aufrufer selbst fuellt
//
// miniaudio bleibt in der Implementierung (pimpl) -- die oeffentlichen Header
// ziehen die 96k-Zeilen-Bibliothek nicht mit.

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "Types.hpp"

namespace sgl {

//------------------------------------------------------------------------------------
// Wave: dekodierte Audiodaten
//------------------------------------------------------------------------------------
class Wave {
public:
  Wave() = default;
  Wave(const Wave &)            = default;
  Wave &operator=(const Wave &) = default;
  Wave(Wave &&) noexcept        = default;
  Wave &operator=(Wave &&) noexcept = default;
  ~Wave() = default;

  bool loadFromFile(const std::string &path);
  bool loadFromMemory(const u8 *data, std::size_t size, const std::string &extension = std::string());

  // Rohdaten setzen (muss zu Channele/ Samplerate passen)
  bool setSamples(std::vector<f32> samples, i32 sampleRate, i32 channels);

  void unload();
  [[nodiscard]] bool isValid() const;

  [[nodiscard]] i32 getFrameCount() const;  // Anzahl Rahmen
  [[nodiscard]] i32 getSampleRate() const;  // Rahmen pro Sekunde
  [[nodiscard]] i32 getChannels() const;    // 1 = mono, 2 = stereo
  [[nodiscard]] static i32 getSampleSize();  // Bytes je Sample (immer 4 bei 32 Bit float)
  [[nodiscard]] i32 getSampleCount() const; // Rahmen * Kanaele

  [[nodiscard]] f32 getDuration() const; // Sekunden

  [[nodiscard]] const std::vector<f32> &getSamples() const;
  std::vector<f32>       &getSamples();

  [[nodiscard]] Wave copy() const;

  // Rahmenbereich behalten (initFrame..finalFrame, beide inklusive)
  bool crop(i32 firstFrame, i32 lastFrame);

  // Samplerate/Kanaele umrechnen (sampleSize muss 32 sein)
  bool convert(i32 sampleRate, i32 channels);

  // Als 16-Bit-PCM-WAV schreiben; bei der Endung .qoa als QOA
  [[nodiscard]] bool saveToFile(const std::string &path) const;

  // Als C-Header mit float-Array schreiben
  [[nodiscard]] bool saveAsCode(const std::string &path, const std::string &variableName = "waveSamples") const;

private:
  std::vector<f32> m_samples;
  i32              m_sampleRate{};
  i32              m_channels{};
};

//------------------------------------------------------------------------------------
// Sound: kurzer Effekt mit mehreren Stimmen
//------------------------------------------------------------------------------------
class Sound {
public:
  Sound();
  ~Sound();
  Sound(Sound &&) noexcept;
  Sound &operator=(Sound &&) noexcept;
  Sound(const Sound &)            = delete;
  Sound &operator=(const Sound &) = delete;

  bool loadFromFile(const std::string &path, i32 voices = 8);
  bool loadFromWave(const Wave &wave, i32 voices = 8);

  void unload();
  [[nodiscard]] bool isValid() const; // Daten dekodiert (Wiedergabe braucht zusaetzlich ein Geraet)

  [[nodiscard]] const Wave &getData() const;
  [[nodiscard]] f32         getDuration() const;
  [[nodiscard]] i32         getVoiceCount() const;

  void play() const;
  void stop() const;
  void pause() const;
  void resume() const;
  [[nodiscard]] bool isPlaying() const;

  void setVolume(f32 volume) const; // 1.0 = normal
  [[nodiscard]] f32  getVolume() const;
  void setPitch(f32 pitch) const; // 1.0 = Originaltonhoehe
  [[nodiscard]] f32  getPitch() const;
  void setPan(f32 pan) const; // -1.0 links .. 1.0 rechts
  [[nodiscard]] f32  getPan() const;
  void setLooping(bool looping) const;
  [[nodiscard]] bool isLooping() const;

  struct Impl; // intern (Definition in Audio.cpp)

private:
  std::unique_ptr<Impl> m_impl;
  Wave                  m_wave;
};

//------------------------------------------------------------------------------------
// Music: gestreamte Wiedergabe
//------------------------------------------------------------------------------------
class Music {
public:
  Music();
  ~Music();
  Music(Music &&) noexcept;
  Music &operator=(Music &&) noexcept;
  Music(const Music &)            = delete;
  Music &operator=(const Music &) = delete;

  bool loadFromFile(const std::string &path);
  bool loadFromMemory(const u8 *data, std::size_t size, const std::string &extension = std::string());

  void unload();
  [[nodiscard]] bool isValid() const;
  [[nodiscard]] bool isStreaming() const; // true = aus der Datei gestreamt

  void play() const;
  void stop() const;
  void pause() const;
  void resume() const;
  [[nodiscard]] bool isPlaying() const;
  [[nodiscard]] bool isPaused() const;

  void seek(f32 seconds) const;
  [[nodiscard]] f32  getTimeLength() const; // Sekunden
  [[nodiscard]] f32  getTimePlayed() const;

  void setVolume(f32 volume) const;
  [[nodiscard]] f32  getVolume() const;
  void setPitch(f32 pitch) const;
  [[nodiscard]] f32  getPitch() const;
  void setPan(f32 pan) const;
  [[nodiscard]] f32  getPan() const;
  void setLooping(bool looping) const;
  [[nodiscard]] bool isLooping() const;

  struct Impl; // intern (Definition in Audio.cpp)

private:
  static bool InitBuffer(Impl& impl, Wave wave);

  std::unique_ptr<Impl> m_impl;
};

//------------------------------------------------------------------------------------
// AudioStream: eigener PCM-Strom, den der Aufrufer fuellt
//------------------------------------------------------------------------------------
class AudioStream {
public:
  AudioStream();
  ~AudioStream();
  AudioStream(AudioStream &&) noexcept;
  AudioStream &operator=(AudioStream &&) noexcept;
  AudioStream(const AudioStream &)            = delete;
  AudioStream &operator=(const AudioStream &) = delete;

  bool load(u32 sampleRate, u32 channels = 2, u32 bufferFrames = 8192);
  void unload();
  [[nodiscard]] bool isValid() const;

  // Rahmen (interleaved) anhaengen; gibt false zurueck, wenn der Puffer voll ist
  bool push(const f32 *samples, i32 frameCount) const;
  void clear() const;
  [[nodiscard]] i32  getQueuedFrames() const;
  [[nodiscard]] i32  getCapacityFrames() const;
  [[nodiscard]] i32  getSampleRate() const;
  [[nodiscard]] i32  getChannels() const;

  void play() const;
  void pause() const;
  void resume() const;
  void stop() const;
  [[nodiscard]] bool isPlaying() const;

  void setVolume(f32 volume) const;
  [[nodiscard]] f32  getVolume() const;
  void setPitch(f32 pitch) const;
  [[nodiscard]] f32  getPitch() const;
  void setPan(f32 pan) const;
  [[nodiscard]] f32  getPan() const;
  void setLooping(bool looping) const;
  [[nodiscard]] bool isLooping() const;

  struct Impl; // intern (Definition in Audio.cpp)

private:
  std::unique_ptr<Impl> m_impl;
};

//------------------------------------------------------------------------------------
// Freie Funktionen
//------------------------------------------------------------------------------------
void InitAudioDevice();
void CloseAudioDevice();
bool IsAudioDeviceReady();
void SetMasterVolume(f32 volume);
f32  GetMasterVolume();

Wave LoadWave(std::string_view fileName);
Wave LoadWaveFromMemory(std::string_view fileType, const u8 *fileData, i32 dataSize);
bool IsWaveValid(const Wave &wave);
bool ExportWave(const Wave &wave, std::string_view fileName);
bool ExportWaveAsCode(const Wave &wave, std::string_view fileName);
Wave WaveCopy(const Wave &wave);
bool WaveCrop(Wave &wave, i32 initFrame, i32 finalFrame);
bool WaveFormat(Wave &wave, i32 sampleRate, i32 sampleSize, i32 channels);
f32 *LoadWaveSamples(const Wave &wave);
void UnloadWaveSamples(const f32 *samples);

Sound LoadSound(std::string_view fileName);
Sound LoadSound(std::string_view fileName, i32 voices);
Sound LoadSoundFromWave(const Wave &wave);
Sound LoadSoundFromWave(const Wave &wave, i32 voices);
Sound LoadSoundAlias(const Sound &source);
bool  IsSoundValid(const Sound &sound);
void  UnloadSound(Sound &sound);
void  PlaySound(const Sound &sound);
void  StopSound(const Sound &sound);
void  PauseSound(const Sound &sound);
void  ResumeSound(const Sound &sound);
bool  IsSoundPlaying(const Sound &sound);
void  SetSoundVolume(const Sound &sound, f32 volume);
void  SetSoundPitch(const Sound &sound, f32 pitch);
void  SetSoundPan(const Sound &sound, f32 pan);

Music LoadMusicStream(std::string_view fileName);
Music LoadMusicStreamFromMemory(std::string_view fileType, const u8 *data, i32 dataSize);
bool  IsMusicValid(const Music &music);
void  UnloadMusicStream(Music &music);
void  PlayMusicStream(const Music &music);
bool  IsMusicStreamPlaying(const Music &music);
void  StopMusicStream(const Music &music);
void  PauseMusicStream(const Music &music);
void  ResumeMusicStream(const Music &music);
void  SeekMusicStream(const Music &music, f32 position);
void  SetMusicVolume(const Music &music, f32 volume);
void  SetMusicPitch(const Music &music, f32 pitch);
void  SetMusicPan(const Music &music, f32 pan);
f32   GetMusicTimeLength(const Music &music); // Sekunden
f32   GetMusicTimePlayed(const Music &music); // Sekunden

AudioStream LoadAudioStream(u32 sampleRate, u32 sampleSize, u32 channels);
bool        IsAudioStreamValid(const AudioStream &stream);
void        UnloadAudioStream(AudioStream &stream);
void        UpdateAudioStream(const AudioStream &stream, const void *data, i32 frameCount);
bool        IsAudioStreamProcessed(const AudioStream &stream);
void        PlayAudioStream(const AudioStream &stream);
void        PauseAudioStream(const AudioStream &stream);
void        ResumeAudioStream(const AudioStream &stream);
bool        IsAudioStreamPlaying(const AudioStream &stream);
void        StopAudioStream(const AudioStream &stream);
void        SetAudioStreamVolume(const AudioStream &stream, f32 volume);
void        SetAudioStreamPitch(const AudioStream &stream, f32 pitch);
void        SetAudioStreamPan(const AudioStream &stream, f32 pan);

}  // namespace sgl
