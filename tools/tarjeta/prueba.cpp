// Prueba de runtime/src/memory_card.cpp con partidas inventadas en una carpeta temporal.
// Hace sobre la imagen lo que haría el SDK: escribir datos, FAT y directorio en su copia más antigua.
//   cmake --build <build> --target gatcha-prueba-tarjeta && <build>/gatcha-prueba-tarjeta <carpeta vacía>
#include "memory_card.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;
using gatcha::MemoryCard;
using Bytes = std::vector<uint8_t>;

static int failures = 0;
#define CHECK(x) \
  do { \
    if (!(x)) { \
      ++failures; \
      std::printf("FALLO línea %d: %s\n", __LINE__, #x); \
    } \
  } while (0)

static uint16_t get(const Bytes& b, size_t at) { return uint16_t(b[at] << 8 | b[at + 1]); }
static void put(Bytes& b, size_t at, unsigned v) {
  b[at] = uint8_t(v >> 8);
  b[at + 1] = uint8_t(v);
}
static void seal(Bytes& b, size_t from, size_t length, size_t out) {
  uint16_t s = 0, n = 0;
  for (size_t i = from; i < from + length; i += 2) {
    s = uint16_t(s + get(b, i));
    n = uint16_t(n + (get(b, i) ^ 0xFFFF));
  }
  put(b, out, s == 0xFFFF ? 0 : s);
  put(b, out + 2, n == 0xFFFF ? 0 : n);
}
static Bytes slurp(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}
static void spit(const fs::path& p, const Bytes& b) {
  std::ofstream(p, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
}
static Bytes sector(const MemoryCard& c, uint32_t n) {
  Bytes b(8192);
  CHECK(c.read(n * 8192, b));
  return b;
}
static void store(MemoryCard& c, uint32_t n, const Bytes& b) {
  CHECK(c.erase_sector(n * 8192));
  for (uint32_t i = 0; i < 8192; i += 128)
    CHECK(c.write(n * 8192 + i, {b.data() + i, 128}));
}
static Bytes entry(const char* name, unsigned first, unsigned blocks) {
  Bytes e(64, 0);
  std::memcpy(e.data(), "GG4E08", 6);
  e[6] = 0xFF;
  std::strncpy(reinterpret_cast<char*>(&e[8]), name, 32);
  put(e, 0x36, first);
  put(e, 0x38, blocks);
  return e;
}

int main(int argc, char** argv) {
  if (argc != 2 || (fs::exists(argv[1]) && !fs::is_empty(argv[1]))) {
    std::fprintf(stderr, "uso: gatcha-prueba-tarjeta <carpeta vacía>\n");
    return 2;
  }
  const fs::path dir = argv[1];
  std::string error;
  {
    // Vacía: identificación, directorios y FAT como en una tarjeta recién formateada.
    MemoryCard c;
    CHECK(c.open(dir, error));
    CHECK(fs::is_empty(dir));
    const Bytes flash(12, 0x5A);
    c.write_id(flash, 0);
    Bytes id = sector(c, 0), again = id;
    seal(again, 0, 508, 508);
    CHECK(id == again && get(id, 32) == 0 && get(id, 34) == 16);
    // Número de serie comprobado como VerifyID (80220260-80220340).
    int64_t r = 0;
    for (int i = 12; i < 20; ++i)
      r = int64_t(uint64_t(r) << 8 | id[size_t(i)]);
    for (size_t i = 0; i < 12; ++i) {
      r = int64_t(uint64_t(r) * 1103515245u + 12345u) >> 16;
      CHECK(id[i] == uint8_t(flash[i] + r));
      r = (int64_t(uint64_t(r) * 1103515245u + 12345u) >> 16) & 0x7FFF;
    }
    CHECK(get(sector(c, 3), 6) == 251 && get(sector(c, 2), 0x1FFA) == 1);

    // Una partida de 3 bloques salteados (7, 5, 9), guardada como el SDK.
    Bytes d = sector(c, 1), f = sector(c, 3), data(3 * 8192);
    for (size_t i = 0; i < data.size(); ++i)
      data[i] = uint8_t(i * 7 + i / 8192);
    const unsigned chain[] = {7, 5, 9};
    for (unsigned i = 0; i < 3; ++i) {
      store(c, chain[i], Bytes(data.begin() + i * 8192, data.begin() + (i + 1) * 8192));
      put(f, chain[i] * 2, i < 2 ? chain[i + 1] : 0xFFFF);
    }
    put(f, 6, 248);
    put(f, 4, 2);
    seal(f, 4, 8188, 0);
    store(c, 3, f);
    const Bytes e = entry("prueba:1", 7, 3);
    std::copy(e.begin(), e.end(), d.begin() + 5 * 64);
    put(d, 0x1FFA, 2);
    seal(d, 0, 8188, 0x1FFC);
    store(c, 1, d);
    CHECK(c.dirty());
    c.sync();
    CHECK(!c.dirty() && c.files() == 1);
    Bytes want = e;
    want.insert(want.end(), data.begin(), data.end());
    CHECK(slurp(dir / "08-GG4E-prueba_1.gci") == want);

    // Directorio a medias (suma mala en la copia nueva): vale la anterior y no se borra nada.
    Bytes torn = d;
    put(torn, 0x1FFA, 3);
    torn[5 * 64] = 0xFF;
    store(c, 2, torn);
    c.sync();
    CHECK(fs::exists(dir / "08-GG4E-prueba_1.gci"));
  }
  {
    // Se vuelve a cargar, junto a ficheros que no valen; esos no se tocan.
    spit(dir / "otro.gci", Bytes(64 + 8192, 1));
    Bytes cut = entry("cortada", 5, 2);
    cut.resize(64 + 8192);
    spit(dir / "08-GG4E-cortada.gci", cut);
    MemoryCard c;
    CHECK(c.open(dir, error));
    CHECK(c.files() == 1 && c.log().size() == 2);
    Bytes d = sector(c, 1);
    CHECK(std::memcmp(&d[8], "prueba:1", 9) == 0 && get(d, 0x36) == 5);
    const Bytes gci = slurp(dir / "08-GG4E-prueba_1.gci");
    for (uint32_t i = 0; i < 3; ++i)
      CHECK(sector(c, 5 + i) == Bytes(gci.begin() + 64 + i * 8192, gci.begin() + 64 + (i + 1) * 8192));
    CHECK(get(sector(c, 4), 6) == 248);
    // El juego la borra: se aparta.
    std::fill_n(d.begin(), 64, uint8_t(0xFF));
    put(d, 0x1FFA, 2);
    seal(d, 0, 8188, 0x1FFC);
    store(c, 1, d);
    c.sync();
    CHECK(!fs::exists(dir / "08-GG4E-prueba_1.gci") && slurp(dir / "borradas/08-GG4E-prueba_1.gci") == gci);
    CHECK(slurp(dir / "08-GG4E-cortada.gci") == cut && fs::exists(dir / "otro.gci"));
    Bytes out(128);
    CHECK(!c.read(256 * 8192 - 64, out) && !c.write(0xFFFFFFF0u, out) && !c.erase_sector(100));
  }
  std::printf(failures ? "%d fallos\n" : "tarjeta: todo bien\n", failures);
  return failures != 0;
}
