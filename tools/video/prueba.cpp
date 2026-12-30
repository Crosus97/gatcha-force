// Prueba de runtime/src/video_fields.cpp con imágenes inventadas. No usa la ISO.
//   cmake --build <build> --target gatcha-prueba-video && <build>/gatcha-prueba-video [<planos de luz de 640x448>]
// Con un volcado (cuadros seguidos, en bloques de 8x4), dice qué hace con cada uno y cuánto tarda.
#include "video_fields.hpp"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <vector>

using gatcha::VideoFields;
using Result = VideoFields::Result;
using Image = std::vector<uint8_t>;

namespace {
constexpr uint32_t kW = 640, kH = 448;
int failures = 0;

// Fondo con degradado y un disco que se mueve: la imagen `n` de la película.
Image film(int n) {
  Image out(size_t(kW) * kH);
  const int cx = 60 + n * 40, cy = 200 + n * 6;
  for (int y = 0; y < int(kH); ++y)
    for (int x = 0; x < int(kW); ++x)
      out[size_t(y) * kW + size_t(x)] =
          (x - cx) * (x - cx) + (y - cy) * (y - cy) < 90 * 90 ? 230 : uint8_t(20 + (x + y) / 16);
  return out;
}

Image fields(const Image& even, const Image& odd) {
  Image out = even;
  for (size_t y = 1; y < kH; y += 2)
    std::copy_n(odd.begin() + long(y * kW), kW, out.begin() + long(y * kW));
  return out;
}

Image to_tiles(const Image& in) {
  Image out;
  for (size_t y = 0; y < kH; y += 4)
    for (size_t x = 0; x < kW; x += 8)
      for (size_t row = 0; row < 4; ++row)
        out.insert(out.end(), in.begin() + long((y + row) * kW + x), in.begin() + long((y + row) * kW + x + 8));
  return out;
}

void check(VideoFields& v, const char* what, const Image& in, Result expected, const Image* image) {
  Image tiled = to_tiles(in);
  const Result r = v.fix(tiled.data(), kW, kH);
  const bool ok = r == expected && (!image || tiled == to_tiles(*image));
  failures += !ok;
  std::printf("%s %s\n", ok ? "ok   " : "FALLO", what);
}
}  // namespace

int main(int argc, char** argv) {
  if (argc > 1) {
    std::ifstream f(argv[1], std::ios::binary);
    Image frame(size_t(kW) * kH);
    VideoFields v;
    unsigned count[3] = {}, n = 0;
    double total = 0, worst = 0;
    while (f.read(reinterpret_cast<char*>(frame.data()), std::streamsize(frame.size()))) {
      const auto t = std::chrono::steady_clock::now();
      const Result r = v.fix(frame.data(), kW, kH);
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
      total += ms;
      worst = ms > worst ? ms : worst;
      ++count[int(r)];
      if (r == Result::Blended)
        std::printf("cuadro %u: mezclado\n", n);
      ++n;
    }
    std::printf("%u cuadros: %u sin tocar, %u tejidos, %u mezclados; %.3f ms de media, %.3f el peor\n", n, count[0],
                count[1], count[2], n ? total / n : 0, worst);
    return 0;
  }
  const Image a = film(0), b = film(1), c = film(2), d = film(3), x = film(7);
  VideoFields v;
  check(v, "primer cuadro, entero", a, Result::Kept, &a);
  check(v, "el mismo otra vez", a, Result::Kept, &a);
  check(v, "pares de A, impares de B: sale A", fields(a, b), Result::Woven, &a);
  check(v, "pares de B, impares de C: sale B", fields(b, c), Result::Woven, &b);
  check(v, "C entero", c, Result::Kept, &c);
  check(v, "D entero, con movimiento", d, Result::Kept, &d);
  const Image cut = fields(x, a);
  Image tiled = to_tiles(cut);
  const bool blended = v.fix(tiled.data(), kW, kH) == Result::Blended;
  failures += !blended;
  std::printf("%s campos que no casan con el anterior: se mezclan\n", blended ? "ok   " : "FALLO");
  Image small(16 * 8, 5);
  failures += v.fix(small.data(), 16, 8) != Result::Kept;
  failures += v.fix(small.data(), 12, 8) != Result::Kept;
  std::printf(failures ? "%d fallos\n" : "Todo bien (%d fallos)\n", failures);
  return failures != 0;
}
