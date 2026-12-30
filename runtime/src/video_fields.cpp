#include "video_fields.hpp"

#include <emmintrin.h>

#include <cstring>

namespace gatcha {
namespace {

constexpr int kStep = 12;  // diferencia con las dos líneas vecinas, hacia el mismo lado, para contar como peinado

__m128i load(const uint8_t* p) { return _mm_loadu_si128(reinterpret_cast<const __m128i*>(p)); }

// 0xFF en los píxeles que se salen de la línea de arriba y de la de abajo hacia el mismo lado.
__m128i combed(const uint8_t* up, const uint8_t* line, const uint8_t* down) {
  const __m128i u = load(up), l = load(line), d = load(down);
  const __m128i above = _mm_min_epu8(_mm_subs_epu8(l, u), _mm_subs_epu8(l, d));
  const __m128i below = _mm_min_epu8(_mm_subs_epu8(u, l), _mm_subs_epu8(d, l));
  const __m128i over = _mm_subs_epu8(_mm_max_epu8(above, below), _mm_set1_epi8(kStep));
  return _mm_xor_si128(_mm_cmpeq_epi8(over, _mm_setzero_si128()), _mm_set1_epi8(-1));
}

// Píxeles peinados con las líneas pares de `even` y las impares de `odd`.
uint64_t count_combed(const uint8_t* even, const uint8_t* odd, uint32_t w, uint32_t h) {
  __m128i total = _mm_setzero_si128();
  for (uint32_t y = 1; y + 1 < h; ++y) {
    const uint8_t* line = (y & 1 ? odd : even) + size_t(y) * w;
    const uint8_t* around = (y & 1 ? even : odd) + size_t(y - 1) * w;
    for (uint32_t x = 0; x < w; x += 16) {
      const __m128i ones = _mm_and_si128(combed(around + x, line + x, around + 2 * size_t(w) + x), _mm_set1_epi8(1));
      total = _mm_add_epi64(total, _mm_sad_epu8(ones, _mm_setzero_si128()));
    }
  }
  uint64_t parts[2];
  std::memcpy(parts, &total, sizeof parts);
  return parts[0] + parts[1];
}

// Entre bloques de 8x4 y líneas.
template <bool ToLines>
void tiles(uint8_t* tiled, uint8_t* lines, uint32_t w, uint32_t h) {
  for (uint32_t y = 0; y < h; y += 4)
    for (uint32_t x = 0; x < w; x += 8)
      for (uint32_t row = 0; row < 4; ++row, tiled += 8) {
        uint8_t* line = lines + size_t(y + row) * w + x;
        ToLines ? std::memcpy(line, tiled, 8) : std::memcpy(tiled, line, 8);
      }
}

}  // namespace

VideoFields::Result VideoFields::fix(uint8_t* luma, uint32_t w, uint32_t h) {
  if (w == 0 || w % 16 != 0 || h < 8 || h % 4 != 0)
    return Result::Kept;
  const size_t size = size_t(w) * h;
  const bool first = w != width_ || h != height_;
  width_ = w;
  height_ = h;
  now_.swap(previous_);
  now_.resize(size);
  previous_.resize(size);
  tiles<true>(luma, now_.data(), w, h);
  const uint64_t own = count_combed(now_.data(), now_.data(), w, h);
  const uint64_t woven = first ? size : count_combed(now_.data(), previous_.data(), w, h);
  const bool weave = woven < own;
  // Si aun así queda más de un 3 % peinado y el doble que en el cuadro anterior, no es detalle de la imagen: es un
  // corte de plano o un cuadro que el juego se ha saltado.
  const uint64_t left = weave ? woven : own;
  const bool blend = left > size / 32 && left > 2 * last_;
  last_ = left;
  if (!weave && !blend)
    return Result::Kept;

  // `now_` se queda como vino, para el cuadro siguiente.
  out_ = now_;
  if (weave)
    for (uint32_t y = 1; y < h; y += 2)
      std::memcpy(&out_[size_t(y) * w], &previous_[size_t(y) * w], w);
  if (blend) {  // en los píxeles peinados y sus vecinos, la media de las líneas pares
    std::vector<uint8_t> marks(size_t(w) + 32);
    for (uint32_t y = 1; y + 1 < h; y += 2) {
      uint8_t* line = &out_[size_t(y) * w];
      const uint8_t *up = line - w, *down = line + w;
      for (uint32_t x = 0; x < w; x += 16)
        _mm_storeu_si128(reinterpret_cast<__m128i*>(&marks[16 + x]), combed(up + x, line + x, down + x));
      for (uint32_t x = 0; x < w; x += 16) {
        const uint8_t* m = &marks[16 + x];
        const __m128i near = _mm_or_si128(_mm_or_si128(load(m - 2), load(m - 1)),
                                          _mm_or_si128(load(m), _mm_or_si128(load(m + 1), load(m + 2))));
        const __m128i mean = _mm_avg_epu8(load(up + x), load(down + x));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(line + x),
                         _mm_or_si128(_mm_and_si128(near, mean), _mm_andnot_si128(near, load(line + x))));
      }
    }
  }
  tiles<false>(luma, out_.data(), w, h);
  return blend ? Result::Blended : Result::Woven;
}

}  // namespace gatcha
