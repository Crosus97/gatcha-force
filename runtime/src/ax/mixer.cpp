// SPDX-License-Identifier: GPL-2.0-or-later
// Ver mixer.hpp. Procedencia: Dolphin (Copyright 2008 Dolphin Emulator Project), AX.cpp, AXVoice.h,
// AXStructs.h y DSPAccelerator.cpp; adaptado a leer las voces directamente, sin lista de órdenes.
#include "mixer.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>

namespace gatcha::ax {
namespace {

// ---- Bloque de voz (AXPB) de 0xE2136399: palabras de 16 bits, big-endian en la RAM ----
struct Volume {
  uint16_t volume, delta;
};
struct Voice {
  uint16_t next_hi, next_lo, this_hi, this_lo;
  uint16_t src_type, coef_select, mixer_control, running, is_stream;
  Volume main_l, main_r, auxa_l, auxa_r, auxb_l, auxb_r, auxb_s, main_s, auxa_s;
  struct {
    uint16_t on, buffer_hi, buffer_lo, shift_l, shift_r, target_l, target_r;
  } itd;
  struct {
    uint16_t count[5], data_hi, data_lo;
  } updates;
  struct {
    int16_t main_l, auxa_l, auxb_l, main_r, auxa_r, auxb_r, main_s, auxa_s, auxb_s;
  } dpop;
  struct {
    int16_t volume, delta;
  } env;
  uint16_t reserved[3];
  struct {
    uint16_t looping, format, loop_hi, loop_lo, end_hi, end_lo, cur_hi, cur_lo;
  } addr;
  struct {
    int16_t coefs[16];
    uint16_t gain, pred_scale;
    int16_t yn1, yn2;
  } adpcm;
  struct {
    uint16_t ratio_hi, ratio_lo, frac;
    int16_t last[4];
  } src;
  struct {
    uint16_t pred_scale, yn1, yn2;
  } loop;
  struct {
    uint16_t on;
    int16_t yn1;
    uint16_t a0;
    int16_t b0;
  } lpf;
  uint16_t loop_counter;
  uint16_t padding[24];
};
static_assert(sizeof(Voice) == kVoiceSize);
static_assert(offsetof(Voice, running) == 0x0E && offsetof(Voice, updates) == 0x44 &&
              offsetof(Voice, addr) == 0x6E && offsetof(Voice, lpf) == 0xBA);
constexpr size_t kVoiceWords = sizeof(Voice) / 2;

enum { kSrcPolyphase = 0, kSrcLinear = 1 };  // cualquier otro: sin remuestreo

uint32_t hilo(uint16_t hi, uint16_t lo) { return uint32_t(hi) << 16 | lo; }
int16_t clamp16(int64_t v) { return int16_t(std::clamp<int64_t>(v, -0x8000, 0x7FFF)); }

uint16_t get16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
uint32_t get32(const uint8_t* p) { return uint32_t(get16(p)) << 16 | get16(p + 2); }
void put16(uint8_t* p, uint16_t v) {
  p[0] = uint8_t(v >> 8);
  p[1] = uint8_t(v);
}
void put32(uint8_t* p, uint32_t v) {
  put16(p, uint16_t(v >> 16));
  put16(p + 2, uint16_t(v));
}

uint8_t* at(const Memory& m, uint32_t address, uint32_t size) {
  const uint32_t segment = address >> 28, offset = address & 0x0FFFFFFFu;
  if ((segment != 0x8 && segment != 0xC && segment != 0) || size > m.ram_size || offset > m.ram_size - size)
    return nullptr;
  return m.ram + offset;
}

// ---- Acelerador del DSP: lee muestras de ARAM y las decodifica (DSPAccelerator::ReadSample) ----
class Reader {
public:
  Reader(const Memory& memory, Voice& v, Missing& missing)
      : aram_(memory.aram), mask_(memory.aram_size - 1), v_(v), missing_(missing) {
    constexpr uint32_t kStartEndMask = 0x3FFFFFFF;
    start_ = hilo(v.addr.loop_hi, v.addr.loop_lo) & kStartEndMask;
    end_ = hilo(v.addr.end_hi, v.addr.end_lo) & kStartEndMask;
    cur_ = hilo(v.addr.cur_hi, v.addr.cur_lo) & kCurrentMask;
    yn1_ = v.adpcm.yn1;
    yn2_ = v.adpcm.yn2;
    pred_scale_ = v.adpcm.pred_scale & 0x7F;
  }

  void store() {
    v_.addr.cur_hi = uint16_t(cur_ >> 16);
    v_.addr.cur_lo = uint16_t(cur_);
    v_.adpcm.yn1 = yn1_;
    v_.adpcm.yn2 = yn2_;
    v_.adpcm.pred_scale = pred_scale_;
  }

  int16_t next() {
    if (stopped_)
      return 0;
    const uint16_t format = v_.addr.format;
    const unsigned size = format & 3, decode = (format >> 2) & 3;
    int16_t raw = 0;
    if (size == 0)
      raw = int16_t(cur_ & 1 ? read(cur_ >> 1) & 0xF : read(cur_ >> 1) >> 4);
    else if (size == 1)
      raw = read(cur_);
    else if (size == 2)
      raw = int16_t(read(cur_ * 2) << 8 | read(cur_ * 2 + 1));
    // Los otros decodificadores leen de un registro del DSP, que no existe.
    if (size == 3 || (decode != 0 && decode != 2)) {
      missing_ = Missing::kSampleFormat;
      return 0;
    }

    const unsigned set = (pred_scale_ >> 4) & 7;
    const int32_t coef1 = v_.adpcm.coefs[set * 2], coef2 = v_.adpcm.coefs[set * 2 + 1];
    int16_t value;
    uint32_t step = 2;
    if (decode == 0) {  // ADPCM
      int32_t nibble = raw & 0xF;
      if (nibble >= 8)
        nibble -= 16;
      const int32_t sample =
          (1 << (pred_scale_ & 0xF)) * nibble + ((0x400 + coef1 * yn1_ + coef2 * yn2_) >> 11);
      value = int16_t(std::clamp<int32_t>(sample, -0x7FFF, 0x7FFF));
      yn2_ = yn1_;
      yn1_ = value;
      ++cur_;
      // Final justo en el borde de un bloque de 16: el DSP salta sin avisar ni leer la cabecera.
      if ((end_ & 0xF) == 0 && cur_ == end_) {
        cur_ = start_ + 1;
      } else if ((end_ & 0xF) == 1 && cur_ == end_ - 1) {
        cur_ = start_;
      } else if ((cur_ & 15) == 0) {
        pred_scale_ = read(cur_ >> 1);
        cur_ += 2;
        step += 2;
      }
    } else {  // PCM
      const unsigned gain = (format >> 4) & 3;
      const int shift = gain == 0 ? 11 : gain == 2 ? 16 : 0;
      const int32_t sample = ((int32_t(int16_t(v_.adpcm.gain)) * raw) >> shift) +
                             (((coef1 * yn1_) >> shift) + ((coef2 * yn2_) >> shift));
      value = int16_t(sample);
      yn2_ = yn1_;
      yn1_ = value;
      ++cur_;
    }
    if (cur_ == end_ + step - 1) {
      cur_ = start_;
      at_end();
    }
    cur_ &= kCurrentMask;
    return value;
  }

private:
  static constexpr uint32_t kCurrentMask = 0xBFFFFFFF;
  uint8_t read(uint32_t address) const { return aram_[address & mask_]; }

  // Fin de la muestra (HLEAccelerator::OnSampleReadEndException).
  void at_end() {
    if (!v_.addr.looping) {
      v_.running = 0;
      stopped_ = true;  // el resto del milisegundo es silencio
      return;
    }
    pred_scale_ = v_.loop.pred_scale & 0x7F;
    if (v_.is_stream != 1) {
      yn1_ = int16_t(v_.loop.yn1);
      yn2_ = int16_t(v_.loop.yn2);
    } else {
      ++v_.loop_counter;
    }
  }

  const uint8_t* aram_;
  uint32_t mask_;
  Voice& v_;
  Missing& missing_;
  uint32_t start_, end_, cur_;
  int16_t yn1_, yn2_;
  uint16_t pred_scale_;
  bool stopped_ = false;
};

// Un milisegundo de una voz a 32 kHz (GetInputSamples y ResampleAudio).
void resample(Reader& in, Voice& v, int16_t* out) {
  if (v.src_type != kSrcLinear && v.src_type != kSrcPolyphase) {
    for (uint32_t i = 0; i < kPerMs; ++i)
      out[i] = in.next();
    std::memcpy(v.src.last, out + kPerMs - 4, sizeof v.src.last);
    return;
  }
  const uint32_t ratio = hilo(v.src.ratio_hi, v.src.ratio_lo);
  uint32_t pos = v.src.frac;
  int16_t history[4];  // circular; `idx` apunta a la más antigua
  std::memcpy(history, v.src.last, sizeof history);
  uint32_t idx = 0;
  for (uint32_t i = 0; i < kPerMs; ++i) {
    pos += ratio;
    while (pos >= 0x10000) {
      history[idx++ & 3] = in.next();
      pos -= 0x10000;
    }
    const uint16_t frac = uint16_t(pos), inverse = uint16_t(-frac);
    const int32_t s0 = history[idx & 3], s1 = history[(idx + 1) & 3];
    // Sin signo a propósito: con fracciones grandes el producto pasa de 31 bits y Dolphin lo deja
    // dar la vuelta; la suma final siempre cabe.
    out[i] = frac ? int16_t(int32_t(uint32_t(s0) * inverse + uint32_t(s1) * frac) >> 16) : int16_t(s0);
  }
  for (uint32_t i = 0; i < 4; ++i)
    v.src.last[i] = history[(idx + i) & 3];
  v.src.frac = uint16_t(pos);
}

void add(int32_t* out, const int16_t* in, Volume& volume, int16_t& dpop, bool ramp) {
  const uint16_t delta = ramp ? volume.delta : 0;
  for (uint32_t i = 0; i < kPerMs; ++i) {
    const int16_t sample = clamp16((int64_t(in[i]) * volume.volume) >> 15);
    out[i] += sample;
    volume.volume = uint16_t(volume.volume + delta);
    dpop = sample;
  }
}

}  // namespace

const char* missing_text(Missing m) {
  switch (m) {
  case Missing::kNone: return "nada";
  case Missing::kBadAddress: return "dirección fuera de la memoria";
  case Missing::kTimeDelay: return "retardo entre oídos (ITD)";
  case Missing::kPolyphase: return "remuestreo polifásico (tabla de la ROM del DSP)";
  case Missing::kSampleFormat: return "formato de muestra que no lee de ARAM";
  }
  return "?";
}

Missing Mixer::mix(const Memory& memory, const Frame& f) {
  Missing missing = Missing::kNone;
  constexpr uint32_t kLrsSize = kSamples * 4, kRampSize = kSamples * 2, kAttackRamps = 11;
  const uint8_t* studio = at(memory, f.studio, kBuses * 6);
  uint8_t* surround = at(memory, f.surround, kLrsSize);
  uint8_t* output = at(memory, f.output, kSamples * 4);
  const uint8_t* ramps = f.compressor ? at(memory, f.ramps, (kAttackRamps + f.release) * kRampSize) : nullptr;
  if (!studio || !surround || !output || (f.compressor && !ramps) || !memory.aram) {
    output_ = false;
    return Missing::kBadAddress;
  }
  output_ = true;

  // Canales: rampa que lleva a cero lo que dejaron las voces cortadas (SetupProcessing).
  for (uint32_t b = 0; b < kBuses; ++b) {
    const int32_t value = int32_t(get32(studio + b * 6));
    const int16_t delta = int16_t(get16(studio + b * 6 + 4));
    for (uint32_t i = 0; i < kSamples; ++i)
      bus_[b][i] = value ? value + int32_t(i) * delta : 0;
  }
  // El envolvente del ciclo anterior entra por igual en izquierda y derecha (SetMainLR). Como en
  // Dolphin, sustituye a la rampa de esos tres canales en vez de sumarse.
  for (uint32_t i = 0; i < kSamples; ++i) {
    bus_[kMainL][i] = bus_[kMainR][i] = int32_t(get32(surround + i * 4));
    bus_[kMainS][i] = 0;
  }

  uint32_t address = f.voices;
  for (uint32_t n = 0; address && n < kVoices; ++n) {
    uint8_t* const raw = at(memory, address, kVoiceSize);
    if (!raw) {
      missing = Missing::kBadAddress;
      break;  // la lista acaba aquí: no se sabe cuál es la voz siguiente
    }
    Voice v;
    uint16_t words[kVoiceWords];
    for (size_t i = 0; i < kVoiceWords; ++i)
      words[i] = get16(raw + i * 2);
    std::memcpy(&v, words, sizeof v);

    uint32_t update = 0;
    const uint32_t update_base = hilo(v.updates.data_hi, v.updates.data_lo);
    for (uint32_t ms = 0; ms < kMillis; ++ms) {
      // Cambios programados para este milisegundo: parejas (palabra del bloque, valor).
      for (uint32_t k = v.updates.count[ms]; k > 0; --k, ++update) {
        const uint8_t* p = update < 32 ? at(memory, update_base + update * 4, 4) : nullptr;
        if (!p || get16(p) >= kVoiceWords) {
          missing = Missing::kBadAddress;
          continue;
        }
        std::memcpy(words, &v, sizeof v);
        words[get16(p)] = get16(p + 2);
        std::memcpy(&v, words, sizeof v);
      }
      if (v.running != 1)
        continue;
      if (v.itd.on)
        missing = Missing::kTimeDelay;
      if (v.src_type == kSrcPolyphase)
        missing = Missing::kPolyphase;

      int16_t samples[kPerMs];
      {
        Reader reader(memory, v, missing);
        resample(reader, v, samples);
        reader.store();
      }
      for (int16_t& s : samples) {
        s = clamp16((int32_t(s) * v.env.volume) >> 15);
        v.env.volume = int16_t(v.env.volume + v.env.delta);
      }
      if (v.lpf.on)
        for (int16_t& s : samples)
          v.lpf.yn1 = s = clamp16((int32_t(v.lpf.a0) * s + int32_t(v.lpf.b0) * v.lpf.yn1) >> 15);

      // Mapa de mixer_control de los microcódigos nuevos (AXUCode::ConvertMixerControl).
      const uint16_t c = v.mixer_control;
      const uint32_t o = ms * kPerMs;
      auto send = [&](uint16_t on, uint16_t ramp, int b, Volume& volume, int16_t& dpop) {
        if (c & on)
          add(bus_[size_t(b)].data() + o, samples, volume, dpop, (c & ramp) != 0);
      };
      send(0x0001, 0x0008, kMainL, v.main_l, v.dpop.main_l);
      send(0x0002, 0x0008, kMainR, v.main_r, v.dpop.main_r);
      send(0x0004, 0x0008, kMainS, v.main_s, v.dpop.main_s);
      send(0x0010, 0x0040, kAuxAL, v.auxa_l, v.dpop.auxa_l);
      send(0x0020, 0x0040, kAuxAR, v.auxa_r, v.dpop.auxa_r);
      send(0x0080, 0x0100, kAuxAS, v.auxa_s, v.dpop.auxa_s);
      send(0x0200, 0x0800, kAuxBL, v.auxb_l, v.dpop.auxb_l);
      send(0x0400, 0x0800, kAuxBR, v.auxb_r, v.dpop.auxb_r);
      send(0x1000, 0x2000, kAuxBS, v.auxb_s, v.dpop.auxb_s);
    }
    std::memcpy(words, &v, sizeof v);
    for (size_t i = 0; i < kVoiceWords; ++i)
      put16(raw + i * 2, words[i]);
    address = hilo(v.next_hi, v.next_lo);
  }

  // Compresor (AXUCode::RunCompressor): si algo pasa del umbral, una rampa de ataque; después,
  // `release` ciclos de vuelta. Las de soltar van detrás de las 11 de ataque.
  compressing_ = false;
  if (f.compressor) {
    bool over = false;
    for (uint32_t i = 0; i < kSamples && !over; ++i)
      over = std::abs(bus_[kMainL][i]) > int(f.threshold) || std::abs(bus_[kMainR][i]) > int(f.threshold);
    const uint8_t* ramp = nullptr;
    if (over) {
      ramp = ramps + compressor_pos_ * kRampSize;
      compressor_pos_ = f.release;
    } else if (compressor_pos_) {
      --compressor_pos_;
      ramp = ramps + (kAttackRamps + compressor_pos_) * kRampSize;
    }
    compressing_ = ramp != nullptr;
    if (ramp)
      for (uint32_t i = 0; i < kSamples; ++i) {
        const uint16_t gain = get16(ramp + i * 2);
        for (int b : {kMainL, kMainR})
          bus_[size_t(b)][i] = int32_t((int64_t(bus_[size_t(b)][i]) * gain) >> 15);
      }
  }

  for (uint32_t i = 0; i < kSamples; ++i) {
    put32(surround + i * 4, uint32_t(bus_[kMainS][i]));
    put16(output + i * 4, uint16_t(clamp16(bus_[kMainR][i])));
    put16(output + i * 4 + 2, uint16_t(clamp16(bus_[kMainL][i])));
  }
  return missing;
}

}  // namespace gatcha::ax
