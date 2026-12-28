// gatcha-texturas: genera las texturas HD a partir del disco del jugador (docs/TEXTURAS-HD.md).
//
//   gatcha-texturas inventario <disco>            cuenta las texturas; no escribe nada
//   gatcha-texturas volcado <disco> <fichero>     para las pruebas: nombre, datos y RGBA de cada una (son datos del
//                                                 juego: nunca dentro del repositorio)
#include "disc.hpp"
#include "texturas/extract.hpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <thread>

int main(int argc, char* argv[]) {
  const bool dump = argc == 4 && std::strcmp(argv[1], "volcado") == 0;
  if (!dump && !(argc == 3 && std::strcmp(argv[1], "inventario") == 0)) {
    std::fprintf(stderr, "uso: gatcha-texturas inventario <disco>\n     gatcha-texturas volcado <disco> <fichero>\n");
    return 2;
  }
  gatcha::Disc disc;
  std::string error;
  if (!disc.open(argv[2], error)) {
    std::fprintf(stderr, "gatcha-texturas: %s\n", error.c_str());
    return 1;
  }
  const auto textures = gatcha::hd::extract(disc, std::thread::hardware_concurrency(), {}, error);
  if (textures.empty()) {
    std::fprintf(stderr, "gatcha-texturas: %s\n", error.c_str());
    return 1;
  }
  std::map<int, std::array<double, 2>> kinds;
  size_t uses = 0;
  std::ofstream out;
  if (dump)
    out.open(argv[3], std::ios::binary);
  for (const auto& t : textures) {
    auto& k = kinds[int(t.kind)];
    k[0] += 1;
    k[1] += double(t.width) * t.height / 1e6;
    uses += t.uses;
    if (dump) {
      const auto pixels = gatcha::hd::decode(t);
      out << t.name << ' ' << t.width << ' ' << t.height << ' ' << int(t.kind) << ' ' << int(t.wrap_s) << ' ' << int(t.wrap_t) << ' '
          << t.entry << '\n';
      out.write(reinterpret_cast<const char*>(pixels.data()), std::streamsize(pixels.size()));
    }
  }
  if (dump && !out.flush()) {
    std::fprintf(stderr, "gatcha-texturas: no se puede escribir %s\n", argv[3]);
    return 1;
  }
  static const char* const names[] = {"para ampliar", "textos", "máscaras"};
  for (const auto& [kind, k] : kinds)
    std::printf("%-13s %5.0f  %6.2f Mtexel\n", names[kind], k[0], k[1]);
  std::printf("%zu texturas, %zu referencias\n", textures.size(), uses);
  return 0;
}
