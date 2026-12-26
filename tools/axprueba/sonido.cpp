// SPDX-License-Identifier: GPL-2.0-or-later
// Compara el sonido que el runtime envía a la tarjeta (--volcado-audio) con el de ModernGekko
// (salida.s16 de prueba.sh), que no empiezan a la vez. Corta la referencia en trozos de 2 s, busca
// cada uno en el del runtime y da el parecido (correlación normalizada) y el desfase.
// Uso: sonido salida.s16 volcado.s16 <desfase esperado en s> [margen en s]
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

static std::vector<float> load(const char* path, bool big) {
  std::vector<float> mono;
  if (std::FILE* f = std::fopen(path, "rb")) {
    uint8_t b[4];
    while (std::fread(b, 1, 4, f) == 4) {
      const int a = int16_t(big ? b[0] << 8 | b[1] : b[1] << 8 | b[0]);
      const int c = int16_t(big ? b[2] << 8 | b[3] : b[3] << 8 | b[2]);
      mono.push_back(float(a + c));
    }
    std::fclose(f);
  }
  return mono;
}
static double corr(const float* a, const float* b, int n, int step) {
  double ab = 0, aa = 0, bb = 0;
  for (int i = 0; i < n; i += step)
    ab += double(a[i]) * b[i], aa += double(a[i]) * a[i], bb += double(b[i]) * b[i];
  return aa > 0 && bb > 0 ? ab / std::sqrt(aa * bb) : 0;
}
int main(int argc, char** argv) {
  if (argc < 4) return 2;
  const auto ref = load(argv[1], true), our = load(argv[2], false);
  constexpr int kRate = 32000, kLen = 2 * kRate;
  double expected = std::atof(argv[3]);
  const double margin = argc > 4 ? std::atof(argv[4]) : 1.0;
  int good = 0, total = 0;
  for (size_t at = 0; at + kLen <= ref.size(); at += kLen) {
    double energy = 0;
    for (int i = 0; i < kLen; ++i) energy += double(ref[at + i]) * ref[at + i];
    if (std::sqrt(energy / kLen) < 50) continue;  // silencio
    double best = -1;
    long where = 0;
    const long mid = long(at) + long(expected * kRate), m = long(margin * kRate);
    for (long s = mid - m; s <= mid + m; ++s) {
      if (s < 0 || size_t(s) + kLen > our.size()) continue;
      const double c = corr(&ref[at], &our[size_t(s)], kLen, 37);
      if (c > best) best = c, where = s;
    }
    if (best < -0.5) continue;
    const double full = corr(&ref[at], &our[size_t(where)], kLen, 1);
    ++total, good += full > 0.95;
    std::printf("%6.1f s: parecido %.4f, desfase %+.4f s\n", double(at) / kRate, full, double(where - long(at)) / kRate);
  }
  std::printf("%d de %d trozos con parecido mayor que 0,95\n", good, total);
}
