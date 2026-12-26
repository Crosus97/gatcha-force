// SPDX-License-Identifier: GPL-2.0-or-later
// Prueba muestra a muestra del mezclador de AX: pasa por runtime/src/ax/mixer.cpp las entradas que
// grabó graba.c en ModernGekko y compara el audio, el envolvente y los bloques de voz resultantes.
// Uso: gzip -dc grabacion.gz | compara [salida.s16]
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../runtime/src/ax/mixer.hpp"

using namespace gatcha::ax;
static bool get(void* p, size_t n) { return std::fread(p, 1, n, stdin) == n; }

int main(int argc, char** argv) {
  std::vector<uint8_t> ram(24u << 20), aram(16u << 20), data;
  const Memory memory{ram.data(), uint32_t(ram.size()), aram.data(), uint32_t(aram.size())};
  Mixer mixer;
  std::FILE* pcm = argc > 1 ? std::fopen(argv[1], "wb") : nullptr;
  uint64_t frames = 0, aram_writes = 0, voices = 0, samples = 0, bad_samples = 0, bad_surround = 0, bad_voices = 0,
           loud = 0, bad_frames = 0, compressed = 0, first_bad = 0, surround_used = 0;
  int worst = 0;
  uint32_t output = 0, surround = 0, pads = 0, max_active = 0;
  std::map<std::string, uint64_t> missing, orders, seen;
  std::map<int, uint64_t> bad_offsets;
  std::vector<uint8_t> active(kVoices);
  bool frame_bad = false;
  int c;
  while ((c = std::getchar()) != EOF) {
    if (c == 'X') {
      char t[16];
      std::snprintf(t, sizeof t, "%02X", std::getchar());
      ++orders[t];
      continue;
    }
    if (c == 'F') {
      uint32_t v[7];
      if (!get(v, sizeof v))
        break;
      Frame f{v[0], v[1], v[2], v[3], v[5] != 0, uint16_t(v[4] >> 16), uint16_t(v[4]), v[5]};
      surround = v[2], output = v[3], pads = v[6];
      // Qué caminos ejercita la grabación (voces en marcha).
      uint32_t n = 0;
      for (uint32_t i = 0; i < kVoices; ++i) {
        const uint8_t* p = &ram[(v[1] & 0x1FFFFFF) + i * kVoiceSize];
        auto w = [&](int o) { return p[o] << 8 | p[o + 1]; };
        active[i] = w(0xE) == 1;
        if (!active[i])
          continue;
        ++n;
        char t[48];
        std::snprintf(t, sizeof t, "mezcla %04X", w(0xC)), ++seen[t];
        std::snprintf(t, sizeof t, "formato %04X bucle %d", w(0x70), w(0x6E)), ++seen[t];
        std::snprintf(t, sizeof t, "remuestreo %d", w(8)), ++seen[t];
        if (w(0xBA)) ++seen["filtro paso bajo"];
        if (w(0x66)) ++seen["envolvente de volumen"];
        if (w(0x44) | w(0x46) | w(0x48) | w(0x4A) | w(0x4C)) ++seen["cambios programados"];
      }
      voices += n, max_active = std::max(max_active, n);
      if (const Missing m = mixer.mix(memory, f); m != Missing::kNone)
        ++missing[missing_text(m)];
      ++frames, compressed += mixer.compressing();
      frame_bad = false;
      continue;
    }
    uint32_t h[2];
    if ((c != 'A' && c != 'M' && c != 'C') || !get(h, 8) || h[1] > aram.size())
      break;
    data.resize(h[1]);
    if (!get(data.data(), h[1]))
      break;
    if (c == 'A') {
      ++aram_writes;
      for (uint32_t i = 0; i < h[1]; ++i)
        aram[(h[0] + i) & (aram.size() - 1)] = data[i];
      continue;
    }
    uint8_t* mine = &ram[h[0] & 0x1FFFFFF];
    if (c == 'C') {
      if (h[0] == output) {
        for (uint32_t i = 0; i < h[1]; i += 2) {
          const int a = int16_t(mine[i] << 8 | mine[i + 1]), b = int16_t(data[i] << 8 | data[i + 1]);
          ++samples, loud += b != 0;
          if (a != b)
            ++bad_samples, worst = std::max(worst, std::abs(a - b)), frame_bad = true;
        }
        if (pcm)
          std::fwrite(mine, 1, h[1], pcm);
      } else if (h[0] == surround) {
        for (uint32_t i = 0; i < h[1]; i += 4) {
          const bool d = std::memcmp(mine + i, &data[i], 4) != 0;
          bad_surround += d, frame_bad |= d;
          surround_used += (data[i] | data[i + 1] | data[i + 2] | data[i + 3]) != 0;
        }
      } else {
        for (uint32_t i = 0; i < kVoices; ++i)
          if (std::memcmp(mine + i * kVoiceSize, &data[i * kVoiceSize], kVoiceSize)) {
            ++bad_voices, frame_bad = true;
            for (uint32_t k = 0; k < kVoiceSize; k += 2)
              if (std::memcmp(mine + i * kVoiceSize + k, &data[i * kVoiceSize + k], 2))
                ++bad_offsets[int(k)];
          }
        if (frame_bad && !bad_frames++)
          first_bad = frames;
      }
    }
    std::memcpy(mine, data.data(), h[1]);
  }
  std::printf("ciclos %llu (%.1f s), lecturas del mando %u, escrituras en ARAM %llu\n", (unsigned long long)frames,
              double(frames) / 200, pads, (unsigned long long)aram_writes);
  std::printf("voces mezcladas %llu, máximo a la vez %u\n", (unsigned long long)voices, max_active);
  std::printf("muestras %llu (distintas de cero %llu): distintas %llu, error máximo %d\n", (unsigned long long)samples,
              (unsigned long long)loud, (unsigned long long)bad_samples, worst);
  std::printf("envolvente distinto %llu (no nulos %llu); bloques de voz distintos %llu; ciclos con algo distinto %llu",
              (unsigned long long)bad_surround, (unsigned long long)surround_used, (unsigned long long)bad_voices,
              (unsigned long long)bad_frames);
  if (bad_frames)
    std::printf(", el primero %llu", (unsigned long long)first_bad);
  std::printf("\nciclos con el compresor actuando %llu\n", (unsigned long long)compressed);
  for (auto& [o, n] : bad_offsets)
    std::printf("  palabra %02X del bloque: %llu\n", o, (unsigned long long)n);
  for (auto& [t, n] : seen)
    std::printf("  caso: %-28s %llu voces-ciclo\n", t.c_str(), (unsigned long long)n);
  for (auto& [t, n] : missing)
    std::printf("  FALTA: %s, %llu ciclos\n", t.c_str(), (unsigned long long)n);
  for (auto& [t, n] : orders)
    std::printf("  ORDEN sin reproducir: %s, %llu\n", t.c_str(), (unsigned long long)n);
  return !frames || bad_frames || !missing.empty() || !orders.empty();
}
