// Comprueba que una release no lleva nada del juego.
//
// El toolchain se comprueba por su procedencia: con el tercer argumento (build/deps/toolchain, que
// tools/fetch-toolchain.py saca de los paquetes oficiales con su sha256), sus cabeceras tienen que ser
// idénticas; los tres binarios se comparan aparte, porque van sin símbolos (cmp con `strip`).
//
//   g++ -std=c++20 -O2 tools/comprueba-release.cpp -o build/comprueba-release
//   build/comprueba-release <carpeta de la release> <main.dol> [<toolchain oficial>]
//
// 1. Ningún fichero con nombre o extensión de datos del juego, de partidas o de código generado.
// 2. Ningún fichero contiene 64 bytes seguidos de main.dol, en ninguna posición. No cuentan los trozos que
//    lleva cualquier programa: rellenos (menos de 12 valores distintos), tablas de enteros consecutivos
//    y de mayúsculas y minúsculas, y el zigzag de JPEG.
// Avisa además de las rutas de la máquina que compiló que hayan quedado dentro.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;
using Bytes = std::vector<char>;

static Bytes read(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}
static uint64_t word(const char* p) {
  uint64_t v;
  std::memcpy(&v, p, 8);
  return v;
}

static bool common(const char* p, size_t n) {
  if (std::set<char>(p, p + n).size() < 12)
    return true;
  std::set<char> steps;
  for (size_t i = 0; i + 4 < n; ++i)
    steps.insert(char(p[i + 4] - p[i]));
  if (steps.size() <= 6)
    return true;
  std::string zigzag;
  for (int d = 0; d < 15; ++d)
    for (int i = 0; i < 8; ++i)
      if (const int y = d % 2 ? i : 7 - i, x = d - y; x >= 0 && x < 8)
        zigzag += char(y * 8 + x);
  // Tablas de tolower y toupper de la biblioteca de C, con los ceros que llevan delante.
  std::string letters(128, '\0');
  for (int c = 0; c < 256; ++c)
    letters += char(c >= 'A' && c <= 'Z' ? c + 32 : c);
  for (int c = 0; c < 256; ++c)
    letters += char(c >= 'a' && c <= 'z' ? c - 32 : c);
  const std::string text(p, n);
  return text == zigzag || letters.find(text) != std::string::npos;
}

int main(int argc, char** argv) {
  if (argc != 3 && argc != 4)
    return 2;
  constexpr size_t kMin = 64, kStep = 32;
  const Bytes dol = read(argv[2]);
  // Una racha de 64 bytes contiene entero algún bloque de 32 alineado a 32 en el DOL: se busca su
  // principio en cada posición de cada fichero y se alarga hacia los dos lados.
  std::unordered_map<uint64_t, std::vector<uint32_t>> blocks;
  std::vector<bool> filter(1u << 24);
  const auto slot = [](uint64_t w) { return size_t((w * 0x9E3779B97F4A7C15ull) >> 40); };
  for (size_t i = 0; i + kStep <= dol.size(); i += kStep) {
    if (std::set<char>(dol.begin() + long(i), dol.begin() + long(i + kStep)).size() < 6)
      continue;
    blocks[word(&dol[i])].push_back(uint32_t(i));
    filter[slot(word(&dol[i]))] = true;
  }
  const std::regex suspect(R"((\.(iso|gcm|rvz|gcz|wbfs|dol|afs|adx|sfd|bnr|gci|raw|sav|tpl)$)|(^chunk_)|(^generated)|(^dol_info)|(^(boot|bi2|fst)\.bin$))",
                           std::regex::icase);
  size_t files = 0, total = 0, bad = 0;
  for (const auto& e : fs::recursive_directory_iterator(argv[1])) {
    if (!e.is_regular_file() || e.is_symlink())
      continue;
    const std::string name = e.path().filename().string(), path = e.path().string();
    if (std::regex_search(name, suspect))
      std::printf("MAL, nombre: %s\n", path.c_str()), ++bad;
    const Bytes d = read(e.path());
    ++files;
    total += d.size();
    if (const fs::path rel = fs::relative(e.path(), argv[1]); *rel.begin() == "toolchain") {
      if (argc == 4 && *++rel.begin() != "bin" && read(fs::path(argv[3]) / fs::relative(rel, "toolchain")) != d)
        std::printf("MAL, no es el fichero oficial: %s\n", path.c_str()), ++bad;
      continue;
    }
    static const std::string kHome = "/home/";
    if (const auto it = std::search(d.begin(), d.end(), kHome.begin(), kHome.end());
        it != d.end())
      std::printf("aviso, ruta: %s: %.60s\n", path.c_str(), std::string(it, std::min(d.end(), it + 60)).c_str());
    for (size_t i = 0; i + kStep <= d.size(); ++i) {
      const uint64_t w = word(&d[i]);
      if (!filter[slot(w)])
        continue;
      const auto found = blocks.find(w);
      if (found == blocks.end())
        continue;
      size_t end = i;
      for (const uint32_t at : found->second) {
        size_t a = 0, b = 0;
        while (i + b < d.size() && at + b < dol.size() && d[i + b] == dol[at + b])
          ++b;
        while (a < i && a < at && d[i - a - 1] == dol[at - a - 1])
          ++a;
        if (a + b < kMin || common(&d[i - a], a + b))
          continue;
        std::printf("MAL, %zu bytes de main.dol (0x%zX) en %s (0x%zX)\n", a + b, at - a, path.c_str(), i - a);
        ++bad;
        end = i + b;
        break;
      }
      i = std::max(i, end);
    }
  }
  std::printf("%zu ficheros, %.1f MiB: %s\n", files, double(total) / (1 << 20), bad ? "HAY PROBLEMAS" : "nada del juego");
  return bad != 0;
}
