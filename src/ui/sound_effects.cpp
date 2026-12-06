// Script sound effects (docs/scripting.md): a tiny deterministic tone synth
// plus fire-and-forget WAV playback with zero library dependencies. Windows
// plays through winmm's PlaySound, macOS through NSSound (sound_effects_mac.mm),
// and Linux/other spawns a detached paplay/pw-play/aplay. Qt Multimedia is
// deliberately not used (absent from the vendored Qt; adding it would grow
// provisioning and packaging on every platform).

#include "ui/sound_effects.hpp"
#include <QDir>

#include <QCoreApplication>
#include <QFile>
#include <QtGlobal>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#ifdef Q_OS_WIN
#include <QTimer>

#ifndef NOMINMAX
#define NOMINMAX  // windows.h min/max macros break std::clamp/min/max
#endif
#include <windows.h>

#include <mmsystem.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#elif !defined(Q_OS_MACOS) && !defined(Q_OS_WASM)
// Q_OS_WASM is excluded: wasm Qt ships no QProcess at all (its no-op playback
// branch below needs none of these).
#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>
#endif

namespace patchy::ui {

namespace {

constexpr int kSampleRate = 44100;
constexpr double kPi = 3.14159265358979323846;

void append_u16(QByteArray& out, std::uint16_t value) {
  out.append(static_cast<char>(value & 0xff));
  out.append(static_cast<char>((value >> 8) & 0xff));
}

void append_u32(QByteArray& out, std::uint32_t value) {
  out.append(static_cast<char>(value & 0xff));
  out.append(static_cast<char>((value >> 8) & 0xff));
  out.append(static_cast<char>((value >> 16) & 0xff));
  out.append(static_cast<char>((value >> 24) & 0xff));
}

#if !defined(Q_OS_MACOS)
bool sound_disabled() { return qEnvironmentVariableIsSet("PATCHY_NO_SOUND"); }
#endif

[[nodiscard]] std::uint32_t read_u32(const QByteArray& bytes, qsizetype offset) {
  const auto* data = reinterpret_cast<const unsigned char*>(bytes.constData()) + offset;
  return static_cast<std::uint32_t>(data[0]) | static_cast<std::uint32_t>(data[1]) << 8 |
         static_cast<std::uint32_t>(data[2]) << 16 | static_cast<std::uint32_t>(data[3]) << 24;
}

[[nodiscard]] std::uint16_t read_u16(const QByteArray& bytes, qsizetype offset) {
  const auto* data = reinterpret_cast<const unsigned char*>(bytes.constData()) + offset;
  return static_cast<std::uint16_t>(data[0] | data[1] << 8);
}

}  // namespace

bool is_well_formed_wav(const QByteArray& wav) {
  if (wav.size() < 12 || !wav.startsWith("RIFF") || wav.mid(8, 4) != "WAVE") {
    return false;
  }
  // The RIFF size is what the players read: it must not reach past the bytes.
  const auto riff_end = static_cast<qint64>(read_u32(wav, 4)) + 8;
  if (riff_end < 12 || riff_end > wav.size()) {
    return false;
  }
  bool have_format = false;
  qint64 offset = 12;
  while (offset + 8 <= riff_end) {
    const auto id = wav.mid(offset, 4);
    const auto size = static_cast<qint64>(read_u32(wav, offset + 4));
    const auto body = offset + 8;
    if (size > riff_end - body) {
      return false;
    }
    if (id == "fmt ") {
      if (size < 16) {
        return false;
      }
      const auto tag = read_u16(wav, body);
      const auto channels = read_u16(wav, body + 2);
      const auto rate = read_u32(wav, body + 4);
      const auto align = read_u16(wav, body + 12);
      const auto bits = read_u16(wav, body + 14);
      // PCM, IEEE float, or WAVE_FORMAT_EXTENSIBLE.
      if ((tag != 1 && tag != 3 && tag != 0xFFFE) || channels < 1 || channels > 8 || rate < 1000 ||
          rate > 384000 || (bits != 8 && bits != 16 && bits != 24 && bits != 32) ||
          align != channels * (bits / 8)) {
        return false;
      }
      have_format = true;
    } else if (id == "data") {
      return have_format && size > 0;
    }
    offset = body + size + (size & 1);  // chunks are padded to an even size
  }
  return false;
}

WavPcm parse_wav(const QByteArray& wav) {
  WavPcm pcm;
  if (!is_well_formed_wav(wav)) {
    return pcm;
  }
  const auto riff_end = static_cast<qint64>(read_u32(wav, 4)) + 8;
  qint64 offset = 12;
  while (offset + 8 <= riff_end) {
    const auto id = wav.mid(offset, 4);
    const auto size = static_cast<qint64>(read_u32(wav, offset + 4));
    const auto body = offset + 8;
    if (id == "fmt ") {
      pcm.format_tag = read_u16(wav, body);
      pcm.channels = read_u16(wav, body + 2);
      pcm.sample_rate = read_u32(wav, body + 4);
      pcm.block_align = read_u16(wav, body + 12);
      pcm.bits = read_u16(wav, body + 14);
      // WAVE_FORMAT_EXTENSIBLE names the real format in its subformat GUID's first word.
      const auto real_tag = pcm.format_tag == 0xFFFE && size >= 26 ? read_u16(wav, body + 24) : pcm.format_tag;
      pcm.is_float = real_tag == 3;
      pcm.format_chunk = wav.mid(body, size);
    } else if (id == "data") {
      // Whole sample frames only: a player handed a partial frame may click or refuse it.
      pcm.data = wav.mid(body, size - size % pcm.block_align);
      return pcm;
    }
    offset = body + size + (size & 1);
  }
  return pcm;
}

QByteArray make_wav(const QByteArray& format_chunk, const QByteArray& data) {
  const auto padded_format = format_chunk.size() + (format_chunk.size() & 1);
  QByteArray wav;
  wav.reserve(20 + padded_format + 8 + data.size() + 1);
  wav.append("RIFF");
  append_u32(wav, static_cast<std::uint32_t>(4 + 8 + padded_format + 8 + data.size() + (data.size() & 1)));
  wav.append("WAVE");
  wav.append("fmt ");
  append_u32(wav, static_cast<std::uint32_t>(format_chunk.size()));
  wav.append(format_chunk);
  if ((format_chunk.size() & 1) != 0) {
    wav.append('\0');
  }
  wav.append("data");
  append_u32(wav, static_cast<std::uint32_t>(data.size()));
  wav.append(data);
  if ((data.size() & 1) != 0) {
    wav.append('\0');
  }
  return wav;
}

int wav_duration_ms(const QByteArray& wav) {
  const auto pcm = parse_wav(wav);
  if (pcm.data.isEmpty()) {
    return 0;
  }
  const auto frames = pcm.data.size() / pcm.block_align;
  return static_cast<int>(frames * 1000 / pcm.sample_rate);
}

QString focus_recording_path(FocusSound sound, const QString& extension) {
  const char* name = nullptr;
  switch (sound) {
    case FocusSound::Rain: name = "rain"; break;
    case FocusSound::WindowRain: name = "window"; break;
    case FocusSound::Thunder: name = "thunder"; break;
    case FocusSound::Wind: name = "wind"; break;
    case FocusSound::Stream: name = "stream"; break;
    case FocusSound::Waterfall: name = "waterfall"; break;
    case FocusSound::Surf: name = "surf"; break;
    case FocusSound::DeepSea: name = "deep"; break;
    case FocusSound::Night: name = "night"; break;
    case FocusSound::Fireplace: name = "fire"; break;
    case FocusSound::Chimes: name = "chimes"; break;
    case FocusSound::Clock: name = "clock"; break;
    case FocusSound::LocalFile: case FocusSound::Count: break;
  }
  if (name) {
#ifdef Q_OS_MACOS
    constexpr auto ambience_directory = "/../Resources/studio-ambience/";
#else
    constexpr auto ambience_directory = "/studio-ambience/";
#endif
    return QCoreApplication::applicationDirPath() + QLatin1String(ambience_directory) + QString::fromLatin1(name) + extension;
  }
  return {};
}
QByteArray build_focus_wav(FocusSound sound) {
  QFile studio(focus_recording_path(sound,QStringLiteral(".wav")));
  if (!studio.fileName().isEmpty() && studio.open(QIODevice::ReadOnly)) {
    const auto recording = studio.readAll();
    if (wav_duration_ms(recording) > 0) return recording;
  }
  constexpr int rate = 22050;
  const int length = rate * (sound == FocusSound::Chimes ? 54 : sound <= FocusSound::Surf ? 8 : 24);
  constexpr int fade = rate / 8;
  std::vector<float> samples(length + fade);
  std::uint32_t seed = 0xcd8192b3u + static_cast<unsigned>(sound) * 0x9e3779b9u;
  double low = 0, drift = 0, bed = 0, slow = 0;
  double impulse = 0;
  const auto decay = [](double t, double rate) { return t >= 0 ? std::exp(-t * rate) : 0.; };
  for (int i = 0; i < length + fade; ++i) {
    seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
    const double white = double(seed) / 2147483648.0 - 1;
    low += .09 * (white - low);
    drift += .003 * (white - drift);
    bed += .025 * (white - bed);
    slow += .0007 * (white - slow);
    const double phase = 2 * kPi * i / length;
    const double seconds = double(i) / rate;
    impulse *= .93;
    if ((seed & 4095) < 6) impulse += white;
    double level = 0;
    switch (sound) {
      case FocusSound::Rain: level = white * .095 + low * .28 + bed * .36; break;
      case FocusSound::Wind: level = (drift * 4 + bed * .25) * (.55 + .16 * std::sin(phase)); break;
      case FocusSound::Surf: level = (low * .18 + drift * 3) * (.46 + .32 * std::sin(phase * 2)); break;
      case FocusSound::WindowRain:
        level = low * .24 + bed * .44 + impulse * .32 + white * .035;
        break;
      case FocusSound::Stream:
        level = (white * .06 + low * .34 + bed * .43) * (.67 + .19 * std::sin(phase * 7))
            + impulse * .10;
        break;
      case FocusSound::Fireplace:
        level = drift * .95 + bed * .27 + impulse * (.32 + .12 * std::sin(phase * 3));
        break;
      case FocusSound::Thunder:
        level = low * .24 + white * .04 + (slow * 15 + drift * 2) *
            (decay(seconds - 3.0, .65) + .75 * decay(seconds - 15.4, .9));
        break;
      case FocusSound::Night:
        level = bed * .14 + low * .035 + .025 *
            std::pow(std::max(0., std::sin(phase * 25)), 4) *
            (.6 + .4 * std::sin(phase * 7)) * std::sin(2 * kPi * 3190 * seconds);
        break;
      case FocusSound::Chimes: {
        // Soft wind under short, irregular clusters of resonant glass taps.
        struct Strike { double at, pitch, force; };
        constexpr Strike strikes[] = {
            {1.6, 1125, .42}, {2.12, 1540, .25}, {8.9, 1320, .46}, {10.1, 1108, .31},
            {13.6, 1194, .52}, {13.97, 1642, .35}, {15.28, 1386, .40}, {15.88, 1162, .62},
            {20.6, 1610, .25}, {23.9, 1264, .40}, {28.7, 1170, .49}, {29.15, 1537, .31},
            {31.4, 1390, .24}, {36.2, 1088, .36}, {38.1, 1502, .33}, {44.9, 1376, .42},
            {45.32, 1150, .56}, {45.9, 1670, .29}, {48.3, 1261, .25}, {52.6, 1420, .34}};
        level = (.43 + .16 * std::sin(phase * 3)) * drift + bed * .055;
        for (const auto& strike : strikes) {
          const double t = seconds - strike.at;
          if (t < 0. || t >= 2.6) continue;
          const double angle = 2 * kPi * strike.pitch * t;
          level += strike.force * .14 * (1 - decay(t, 115)) *
              (decay(t, 2.9) * std::sin(angle) + .28 * decay(t, 5.1) * std::sin(angle * 1.71) +
               .22 * decay(t, 7.2) * std::sin(angle * 2.47) + .11 * decay(t, 12) * std::sin(angle * 3.53));
        }
        break;
      }
      case FocusSound::Waterfall:
        level = white * .12 + low * .31 + bed * .44 + drift * 1.2;
        break;
      case FocusSound::Clock: {
        const double beat = std::fmod(seconds, 1.);
        level = bed * .065 + .17 * std::exp(-beat * 170) *
            (low + .8 * std::sin(2 * kPi * 1350 * beat));
        break;
      }
      case FocusSound::DeepSea:
        level = (drift * 2.6 + slow * 4 + bed * .25) * (.56 + .25 * std::sin(phase * 2));
        break;
      case FocusSound::LocalFile: case FocusSound::Count: break;
    }
    samples[i] = float(level);
  }
  // Balance the scenes by RMS, with a lower target for isolated taps and thunder.
  // The soft peak ceiling also leaves headroom when three scenes peak together.
  double energy = 0;
  for (int i = 0; i < length; ++i) energy += double(samples[i]) * samples[i];
  const bool sparse = sound == FocusSound::Chimes || sound == FocusSound::Clock ||
      sound == FocusSound::Night || sound == FocusSound::Thunder;
  const double targetRms = sparse ? .087 : .135;
  const double boost = targetRms / std::max(.001, std::sqrt(energy / length));
  constexpr double peak = .5;
  QByteArray format, data;
  append_u16(format,1); append_u16(format,1);
  append_u32(format,rate); append_u32(format,rate * 2);
  append_u16(format,2); append_u16(format,16);
  data.reserve(length * 2);
  for (int i = 0; i < length; ++i) {
    const double blend = i < fade ? double(i) / fade : 1.;
    const double value = samples[i] * blend + (i < fade ? samples[i + length] * (1. - blend) : 0.);
    const double balanced = peak * std::tanh(value * boost / peak);
    append_u16(data, static_cast<std::uint16_t>(static_cast<std::int16_t>(balanced * 32767)));
  }
  return make_wav(format,data);
}

QByteArray build_tone_wav(double frequency_hz, int duration_ms, double volume, ToneWave wave) {
  frequency_hz = std::clamp(frequency_hz, 20.0, 20000.0);
  duration_ms = std::clamp(duration_ms, 1, 4000);
  volume = std::clamp(volume, 0.0, 1.0);
  const int sample_count = std::max(1, kSampleRate * duration_ms / 1000);
  // 0.6 leaves headroom; a square wave carries more energy than a sine of the
  // same peak, so it is pulled down to sound equally loud.
  const double amplitude =
      volume * (wave == ToneWave::Square ? 0.45 : 0.6) * 32767.0;
  const int attack_samples = std::min(sample_count / 4, kSampleRate * 5 / 1000);
  const int release_samples = std::min(sample_count / 4, kSampleRate * 5 / 1000);
  const double omega = 2.0 * kPi * frequency_hz / kSampleRate;

  QByteArray data;
  data.reserve(sample_count * 2);
  for (int i = 0; i < sample_count; ++i) {
    double value = std::sin(omega * i);
    if (wave == ToneWave::Square) {
      value = value >= 0.0 ? 1.0 : -1.0;
    }
    double envelope = std::exp(-3.0 * i / sample_count);  // plucky blip, not an organ tone
    if (attack_samples > 0 && i < attack_samples) {
      envelope *= static_cast<double>(i) / attack_samples;
    }
    if (release_samples > 0 && i >= sample_count - release_samples) {
      envelope *= static_cast<double>(sample_count - i) / release_samples;
    }
    const auto sample =
        static_cast<std::int16_t>(std::lround(value * envelope * amplitude));
    data.append(static_cast<char>(sample & 0xff));
    data.append(static_cast<char>((sample >> 8) & 0xff));
  }

  QByteArray wav;
  wav.reserve(44 + data.size());
  wav.append("RIFF");
  append_u32(wav, 36 + static_cast<std::uint32_t>(data.size()));
  wav.append("WAVE");
  wav.append("fmt ");
  append_u32(wav, 16);
  append_u16(wav, 1);  // PCM
  append_u16(wav, 1);  // mono
  append_u32(wav, kSampleRate);
  append_u32(wav, kSampleRate * 2);  // byte rate
  append_u16(wav, 2);                // block align
  append_u16(wav, 16);               // bits per sample
  wav.append("data");
  append_u32(wav, static_cast<std::uint32_t>(data.size()));
  wav.append(data);
  return wav;
}

#ifdef Q_OS_WIN

namespace {

// play_wav_loop's checks: the loop's samples (empty when refused) and the intro's,
// which stay only when they share the loop's format.
struct LoopParts {
  WavPcm loop;
  QByteArray intro_data;
};

LoopParts loop_parts(const QByteArray& intro, const QByteArray& loop) {
  LoopParts parts;
  if (sound_disabled() || wav_duration_ms(loop) < kMinWavLoopMs) {
    return parts;
  }
  parts.loop = parse_wav(loop);
  if (const auto intro_pcm = parse_wav(intro);
      !intro_pcm.data.isEmpty() && intro_pcm.format_chunk == parts.loop.format_chunk) {
    parts.intro_data = intro_pcm.data;
  }
  return parts;
}

}  // namespace

namespace {

// The loop channel: its own waveOut device, the intro buffer queued ahead of a loop
// buffer marked to repeat (WHDR_BEGINLOOP | WHDR_ENDLOOP), so the hand-over and every
// repeat are sample-exact. The buffers stay alive until the device is reset.
struct WaveLoop {
  HWAVEOUT device = nullptr;
  QByteArray format;
  QByteArray intro;
  QByteArray loop;
  WAVEHDR intro_header{};
  WAVEHDR loop_header{};
};

WaveLoop& focus_wave(FocusSound sound) {
  static std::array<WaveLoop, static_cast<int>(FocusSound::Count)> tracks{};
  return tracks[static_cast<int>(sound)];
}

WaveLoop& wave_loop() {
  static WaveLoop state;
  return state;
}

}  // namespace

static void start_wave_state(WaveLoop& state, const QByteArray& intro, const QByteArray& loop) {
  auto parts = loop_parts(intro, loop);
  if (parts.loop.data.isEmpty()) {
    return;
  }
  // waveOut takes the "fmt " body as a WAVEFORMATEX (or WAVEFORMATEXTENSIBLE); a plain
  // 16-byte PCM body lacks the cbSize field.
  state.format = parts.loop.format_chunk;
  if (state.format.size() < 18) {
    state.format.append(18 - state.format.size(), '\0');
  }
  if (waveOutOpen(&state.device, WAVE_MAPPER, reinterpret_cast<const WAVEFORMATEX*>(state.format.constData()), 0, 0,
                  CALLBACK_NULL) != MMSYSERR_NOERROR) {
    state = WaveLoop{};
    return;
  }
  state.intro = std::move(parts.intro_data);
  state.loop = std::move(parts.loop.data);
  if (!state.intro.isEmpty()) {
    state.intro_header.lpData = state.intro.data();
    state.intro_header.dwBufferLength = static_cast<DWORD>(state.intro.size());
    waveOutPrepareHeader(state.device, &state.intro_header, sizeof(WAVEHDR));
    waveOutWrite(state.device, &state.intro_header, sizeof(WAVEHDR));
  }
  state.loop_header.lpData = state.loop.data();
  state.loop_header.dwBufferLength = static_cast<DWORD>(state.loop.size());
  // Prepare wants dwFlags zero; the loop flags go on between prepare and write.
  waveOutPrepareHeader(state.device, &state.loop_header, sizeof(WAVEHDR));
  state.loop_header.dwFlags |= WHDR_BEGINLOOP | WHDR_ENDLOOP;
  state.loop_header.dwLoops = 0xFFFFFFFF;  // stop_wav_loop ends it, never the count
  waveOutWrite(state.device, &state.loop_header, sizeof(WAVEHDR));
}

static void stop_wave_state(WaveLoop& state) {
  if (state.device == nullptr) {
    return;
  }
  // Reset returns every queued buffer before they are unprepared and freed.
  waveOutReset(state.device);
  if (!state.intro.isEmpty()) {
    waveOutUnprepareHeader(state.device, &state.intro_header, sizeof(WAVEHDR));
  }
  waveOutUnprepareHeader(state.device, &state.loop_header, sizeof(WAVEHDR));
  waveOutClose(state.device);
  state = WaveLoop{};
}

void play_wav_loop(QByteArray intro, QByteArray loop) {
  stop_wave_state(wave_loop());
  start_wave_state(wave_loop(), intro, loop);
}
void stop_wav_loop() { stop_wave_state(wave_loop()); }
// The bundled tracks are short. Decode one recording to PCM before queueing it
// on the same gapless looping device used by the synthesized ambience.
static QByteArray decode_focus_recording(const QString& path) {
  using Microsoft::WRL::ComPtr;
  if (FAILED(MFStartup(MF_VERSION,MFSTARTUP_LITE))) return {};
  struct Shutdown { ~Shutdown() { MFShutdown(); } } shutdown;
  ComPtr<IMFSourceReader> reader;
  const auto native=QDir::toNativeSeparators(path).toStdWString();
  if (FAILED(MFCreateSourceReaderFromURL(native.c_str(),nullptr,&reader))) return {};
  constexpr DWORD stream=MF_SOURCE_READER_FIRST_AUDIO_STREAM;
  ComPtr<IMFMediaType> pcm,actual;
  if (FAILED(MFCreateMediaType(&pcm)) ||
      FAILED(pcm->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio)) ||
      FAILED(pcm->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM)) ||
      FAILED(reader->SetCurrentMediaType(stream,nullptr,pcm.Get())) ||
      FAILED(reader->GetCurrentMediaType(stream,&actual))) return {};
  WAVEFORMATEX* format=nullptr;
  UINT32 size=0;
  if (FAILED(MFCreateWaveFormatExFromMFMediaType(actual.Get(),&format,&size))) return {};
  QByteArray fmt(reinterpret_cast<const char*>(format),size);
  CoTaskMemFree(format);
  QByteArray samples;
  while (samples.size()<128*1024*1024) {
    DWORD flags=0;
    ComPtr<IMFSample> sample;
    if (FAILED(reader->ReadSample(stream,0,nullptr,&flags,nullptr,&sample)) ||
        (flags & MF_SOURCE_READERF_ERROR)) return {};
    if (sample) {
      ComPtr<IMFMediaBuffer> buffer;
      BYTE* data=nullptr;
      DWORD bytes=0;
      if (FAILED(sample->ConvertToContiguousBuffer(&buffer)) ||
          FAILED(buffer->Lock(&data,nullptr,&bytes))) return {};
      samples.append(reinterpret_cast<const char*>(data),bytes);
      buffer->Unlock();
    }
    if (flags & MF_SOURCE_READERF_ENDOFSTREAM) return make_wav(fmt,samples);
  }
  return {};
}
bool start_focus_file(const QString& path, double volume, FocusSound sound) {
  stop_focus_audio(sound);
  if (path.contains('"') || qEnvironmentVariableIsSet("PATCHY_NO_SOUND")) return false;
  if (sound!=FocusSound::LocalFile) {
    const auto wav=decode_focus_recording(path);
    return !wav.isEmpty() && start_focus_audio(sound,wav,volume);
  }
  const auto command = QStringLiteral("open \"%1\" alias patchyFocusFile").arg(QDir::toNativeSeparators(path));
  if (mciSendStringW(reinterpret_cast<LPCWSTR>(command.utf16()), nullptr, 0, nullptr)) return false;
  set_focus_audio_volume(sound, volume);
  if (!mciSendStringW(L"play patchyFocusFile repeat", nullptr, 0, nullptr)) return true;
  stop_focus_audio(sound);
  return false;
}
bool start_focus_audio(FocusSound sound, const QByteArray& wav, double volume) {
  auto& track = focus_wave(sound);
  stop_wave_state(track);
  start_wave_state(track, {}, wav);
  set_focus_audio_volume(sound, volume);
  return track.device != nullptr;
}
void stop_focus_audio(FocusSound sound) {
  if (sound == FocusSound::LocalFile) mciSendStringW(L"close patchyFocusFile", nullptr, 0, nullptr);
  else stop_wave_state(focus_wave(sound));
}
void pause_focus_audio(FocusSound sound) {
  if (sound == FocusSound::LocalFile) { mciSendStringW(L"pause patchyFocusFile", nullptr, 0, nullptr); return; }
  if (auto device = focus_wave(sound).device) waveOutPause(device);
}
bool resume_focus_audio(FocusSound sound) {
  if (sound == FocusSound::LocalFile) return !mciSendStringW(L"resume patchyFocusFile", nullptr, 0, nullptr);
  auto device = focus_wave(sound).device;
  return device && waveOutRestart(device) == MMSYSERR_NOERROR;
}
void set_focus_audio_volume(FocusSound sound, double volume) {
  if (sound == FocusSound::LocalFile) {
    const auto cmd = QStringLiteral("setaudio patchyFocusFile volume to %1").arg(qRound(std::clamp(volume, 0., 1.) * 1000));
    mciSendStringW(reinterpret_cast<LPCWSTR>(cmd.utf16()), nullptr, 0, nullptr);
    return;
  }
  if (auto device = focus_wave(sound).device) {
    const auto gain = DWORD(std::clamp(volume,0.,1.) * 65535);
    waveOutSetVolume(device,gain | (gain << 16));
  }
}
bool wav_loop_active() { return wave_loop().device != nullptr; }

void wake_audio_output() {
  if (sound_disabled()) {
    return;
  }
  // One silent buffer on its own device, closed once it has played out.
  struct WakeStream {
    HWAVEOUT device = nullptr;
    QByteArray silence;
    WAVEHDR header{};
  };
  static WakeStream wake;
  if (wake.device != nullptr) {
    return;  // already awake
  }
  constexpr std::uint32_t kRate = 22050;
  WAVEFORMATEX format{};
  format.wFormatTag = WAVE_FORMAT_PCM;
  format.nChannels = 1;
  format.nSamplesPerSec = kRate;
  format.wBitsPerSample = 16;
  format.nBlockAlign = 2;
  format.nAvgBytesPerSec = kRate * 2;
  if (waveOutOpen(&wake.device, WAVE_MAPPER, &format, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) {
    wake.device = nullptr;
    return;
  }
  wake.silence = QByteArray(static_cast<qsizetype>(kRate) * 2 * kAudioWakeStreamMs / 1000, '\0');
  wake.header = WAVEHDR{};
  wake.header.lpData = wake.silence.data();
  wake.header.dwBufferLength = static_cast<DWORD>(wake.silence.size());
  waveOutPrepareHeader(wake.device, &wake.header, sizeof(WAVEHDR));
  waveOutWrite(wake.device, &wake.header, sizeof(WAVEHDR));
  QTimer::singleShot(kAudioWakeStreamMs + 200, [] {
    if (wake.device == nullptr) {
      return;
    }
    waveOutReset(wake.device);
    waveOutUnprepareHeader(wake.device, &wake.header, sizeof(WAVEHDR));
    waveOutClose(wake.device);
    wake.device = nullptr;
    wake.silence.clear();
  });
}

void play_wav_bytes(QByteArray wav) {
  if (!is_well_formed_wav(wav) || sound_disabled()) {
    return;
  }
  // PlaySound reads the buffer asynchronously, so it must outlive the call;
  // the static keeps it alive until the next sound, which cancels the current
  // one (acceptable for game blips, and how PlaySound behaves anyway). The
  // current sound is stopped BEFORE its buffer is replaced: winmm may still be
  // reading it, and freeing it first is a read after free.
  static QByteArray playing;
  PlaySoundW(nullptr, nullptr, 0);
  playing = std::move(wav);
  PlaySoundW(reinterpret_cast<LPCWSTR>(playing.constData()), nullptr,
             SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

void play_wav_file(const QString& path) {
  if (sound_disabled()) {
    return;
  }
  // Through the memory path: SND_FILENAME keeps the file in use for the whole
  // async playback, and callers validated size and header already.
  QFile file(path);
  if (file.open(QIODevice::ReadOnly)) {
    play_wav_bytes(file.readAll());
  }
}

#elif defined(Q_OS_WASM)

// No QProcess (or any process) exists in the browser; script sounds are a
// silent no-op until a Web Audio backend is worth writing. build_tone_wav
// above stays shared so the synth logic keeps compiling on every platform,
// and the sound_disabled() gate keeps the same shape as the real backends.
void play_wav_bytes(QByteArray wav) {
  if (!is_well_formed_wav(wav) || sound_disabled()) {
    return;
  }
}

void play_wav_file(const QString& /*path*/) {}

void play_wav_loop(QByteArray /*intro*/, QByteArray /*loop*/) {}

void stop_wav_loop() {}

bool wav_loop_active() { return false; }

void wake_audio_output() {}

#elif !defined(Q_OS_MACOS)

namespace {

// paplay covers PulseAudio and PipeWire's pulse shim; pw-play covers bare
// PipeWire; aplay (ALSA) is the last resort. None installed = silent no-op.
QStringList player_command(const QString& wav_path) {
  const auto paplay = QStandardPaths::findExecutable(QStringLiteral("paplay"));
  if (!paplay.isEmpty()) {
    return {paplay, wav_path};
  }
  const auto pw_play = QStandardPaths::findExecutable(QStringLiteral("pw-play"));
  if (!pw_play.isEmpty()) {
    return {pw_play, wav_path};
  }
  const auto aplay = QStandardPaths::findExecutable(QStringLiteral("aplay"));
  if (!aplay.isEmpty()) {
    return {aplay, QStringLiteral("-q"), wav_path};
  }
  return {};
}

}  // namespace

void play_wav_bytes(QByteArray wav) {
  if (!is_well_formed_wav(wav) || sound_disabled()) {
    return;
  }
  // The detached player streams from disk, so the temp file must outlive it:
  // tones cap at 4 s, so a lazy timer delete is plenty.
  static int counter = 0;
  const auto path = QDir::temp().absoluteFilePath(
      QStringLiteral("patchy-sfx-%1-%2.wav")
          .arg(QCoreApplication::applicationPid())
          .arg(counter++));
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    return;
  }
  file.write(wav);
  file.close();
  const auto command = player_command(path);
  if (command.isEmpty()) {
    QFile::remove(path);
    return;
  }
  QProcess::startDetached(command.first(), command.mid(1));
  QTimer::singleShot(15000, [path] { QFile::remove(path); });
}

void play_wav_file(const QString& path) {
  if (sound_disabled()) {
    return;
  }
  const auto command = player_command(path);
  if (!command.isEmpty()) {
    QProcess::startDetached(command.first(), command.mid(1));
  }
}

// No loop channel on Linux: looping would mean keeping an external player process fed
// for every stroke, and a sound is not worth that risk on every install. The intro
// plays once through play_wav_bytes; the loop is skipped.
void play_wav_loop(QByteArray intro, QByteArray /*loop*/) {
  if (!intro.isEmpty()) {
    play_wav_bytes(std::move(intro));
  }
}

void stop_wav_loop() {}

bool wav_loop_active() { return false; }

// Like the loop, a silent stream would mean another player process; Linux skips it.
void wake_audio_output() {}

#endif  // platform playback (macOS lives in sound_effects_mac.mm)

#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
bool start_focus_file(const QString&, double, FocusSound) { return false; }
bool start_focus_audio(FocusSound, const QByteArray&, double) { return false; }
void stop_focus_audio(FocusSound) {}
void pause_focus_audio(FocusSound) {}
bool resume_focus_audio(FocusSound) { return false; }
void set_focus_audio_volume(FocusSound, double) {}
#endif

}  // namespace patchy::ui
