#include "audio_out.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <vector>

namespace gatcha {
namespace {
constexpr int kFrameBytes = 4;  // estéreo de 16 bits
double to_ms(int bytes) { return double(bytes) / kFrameBytes * 1000.0 / AudioOut::kRate; }
}  // namespace

bool AudioOut::open(std::string& error) {
  const SDL_AudioSpec spec{SDL_AUDIO_S16, 2, kRate};
  if (!SDL_InitSubSystem(SDL_INIT_AUDIO) ||
      !(stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr))) {
    error = SDL_GetError();
    return false;
  }
  SDL_AudioSpec device{};
  int device_frames = 0;
  SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(stream_), &device, &device_frames);
  std::printf("[audio] salida: %s, %d Hz, %d canales, bloques de %d muestras (%.1f ms)\n",
              SDL_GetCurrentAudioDriver(), device.freq, device.channels, device_frames,
              device.freq ? device_frames * 1000.0 / device.freq : 0.0);
  SDL_ResumeAudioStreamDevice(stream_);
  return true;
}

bool AudioOut::dump_to(const std::string& path) {
  dump_.open(path, std::ios::binary);
  return dump_.is_open();
}

void AudioOut::put_silence(double ms) {
  const std::vector<int16_t> zero(size_t(ms * kRate / 1000.0) * 2, 0);
  SDL_PutAudioStreamData(stream_, zero.data(), int(zero.size() * sizeof(int16_t)));
}

void AudioOut::push(const uint8_t* block) {
  int16_t pcm[kBlockFrames * 2];
  for (int i = 0; i < kBlockFrames; ++i) {
    const uint8_t* p = block + i * kFrameBytes;
    pcm[i * 2] = int16_t(p[2] << 8 | p[3]);
    pcm[i * 2 + 1] = int16_t(p[0] << 8 | p[1]);
  }
  if (dump_.is_open()) {
    dump_.write(reinterpret_cast<const char*>(pcm), sizeof pcm);
    dump_.flush();  // el proceso termina sin destructores
  }
  if (!stream_)
    return;

  const double queued = to_ms(std::max(0, SDL_GetAudioStreamQueued(stream_)));
  if (!started_ || queued <= 0.0) {
    // Primera vez, o la tarjeta se ha quedado sin nada: se rehace el colchón de una vez.
    if (started_)
      ++underruns_;
    started_ = true;
    put_silence(kTargetMs);
    level_ms_ = kTargetMs;
  } else {
    if (queued > kMaxMs) {
      ++dropped_;  // el juego va por delante de la tarjeta más de lo que se puede absorber
      return;
    }
    min_ms_ = std::min(min_ms_, queued);
    max_ms_ = std::max(max_ms_, queued);
    // La tarjeta se lleva los datos a tirones, así que se mira la media (constante de 1 s).
    level_ms_ += (queued - level_ms_) / 200.0;
  }
  sum_ms_ += queued;
  ++blocks_;
  ratio_ = 1.0 + std::clamp((level_ms_ - kTargetMs) / kTargetMs, -1.0, 1.0) * kMaxAdjust;
  if (blocks_ % 20 == 0) {  // diez veces por segundo basta
    SDL_SetAudioStreamFrequencyRatio(stream_, float(ratio_));
    min_ratio_ = std::min(min_ratio_, ratio_);
    max_ratio_ = std::max(max_ratio_, ratio_);
  }
  SDL_PutAudioStreamData(stream_, pcm, int(sizeof pcm));
}

void AudioOut::pause(bool paused) {
  if (stream_)
    paused ? SDL_PauseAudioStreamDevice(stream_) : SDL_ResumeAudioStreamDevice(stream_);
}

void AudioOut::report() const {
  if (!blocks_)
    return;
  std::printf("  salida: %" PRIu64 " bloques, %" PRIu64 " cortes (cola vacía), %" PRIu64
              " bloques tirados; colchón %.1f ms de media (%.1f a %.1f); velocidad de %+.3f %% a %+.3f %%\n",
              blocks_, underruns_, dropped_, sum_ms_ / double(blocks_), min_ms_, max_ms_, (min_ratio_ - 1.0) * 100.0,
              (max_ratio_ - 1.0) * 100.0);
}

}  // namespace gatcha
