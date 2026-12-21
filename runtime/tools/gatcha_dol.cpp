// gatcha-dol: saca main.dol de la ISO del jugador con nod, para que DolRecomp genere el módulo.
//
// Uso: gatcha-dol <imagen del disco> <carpeta de salida>
// Escribe <salida>/main.dol y <salida>/dol_info.h (tamaño y FNV-1a del DOL: el runtime comprueba
// al arrancar que el disco es el mismo con el que se generó el módulo).
#include "disc.hpp"

#include <cinttypes>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

int main(int argc, char* argv[]) {
  if (argc != 3) {
    std::fprintf(stderr, "uso: gatcha-dol <imagen del disco> <carpeta de salida>\n");
    return 2;
  }
  gatcha::Disc disc;
  std::string error;
  if (!disc.open(argv[1], error)) {
    std::fprintf(stderr, "gatcha-dol: %s\n", error.c_str());
    return 1;
  }
  const fs::path out = argv[2];
  fs::create_directories(out);
  const auto dol = disc.dol();
  {
    std::ofstream f(out / "main.dol", std::ios::binary);
    f.write(reinterpret_cast<const char*>(dol.data()), static_cast<std::streamsize>(dol.size()));
    if (!f) {
      std::fprintf(stderr, "gatcha-dol: no se puede escribir %s\n", (out / "main.dol").string().c_str());
      return 1;
    }
  }
  const uint64_t hash = gatcha::fnv1a64(dol);
  {
    std::ofstream f(out / "dol_info.h");
    char text[256];
    std::snprintf(text, sizeof text,
                  "// Generado por gatcha-dol a partir del disco del jugador.\n"
                  "#define GATCHA_DOL_SIZE %zuu\n"
                  "#define GATCHA_DOL_FNV1A64 0x%016" PRIX64 "ull\n",
                  dol.size(), hash);
    f << text;
  }
  std::printf("gatcha-dol: main.dol de %zu bytes, FNV-1a 0x%016" PRIX64 "\n", dol.size(), hash);
  return 0;
}
