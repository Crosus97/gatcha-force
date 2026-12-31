// Carga en Linux la DLL del módulo hecha con llvm-mingw, para compararla con el módulo de Linux en el mismo proceso.
// Solo vale para ese módulo: sin TLS, sin constructores y con pocas importaciones. Sus funciones usan la convención de
// Windows (ms_abi). No se ejecuta DllMain: solo prepara la biblioteca de C, que aquí pone Linux.
#pragma once

#include <sys/mman.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#define MS_ABI __attribute__((ms_abi))

class PeModule {
public:
  explicit PeModule(const char* path) {
    std::ifstream f(path, std::ios::binary);
    const std::vector<uint8_t> file{std::istreambuf_iterator<char>(f), {}};
    if (file.size() < 0x400 || std::memcmp(file.data(), "MZ", 2) != 0)
      die("no es una DLL: ", path);
    const uint8_t* pe = file.data() + at<uint32_t>(file.data(), 0x3C);
    const uint8_t* opt = pe + 24;
    if (at<uint16_t>(pe, 4) != 0x8664 || at<uint16_t>(opt, 0) != 0x20B)
      die("no es una DLL de 64 bits: ", path);
    const size_t size = at<uint32_t>(opt, 56);
    base_ = static_cast<uint8_t*>(mmap(nullptr, size, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (base_ == MAP_FAILED)
      die("sin memoria para ", path);
    std::memcpy(base_, file.data(), at<uint32_t>(opt, 60));
    const uint8_t* section = opt + at<uint16_t>(pe, 20);
    for (int i = at<uint16_t>(pe, 6); i-- > 0; section += 40)
      std::memcpy(base_ + at<uint32_t>(section, 12), file.data() + at<uint32_t>(section, 20),
                  std::min(at<uint32_t>(section, 8), at<uint32_t>(section, 16)));
    const auto directory = [&](int i) { return at<uint32_t>(opt, size_t(112 + 8 * i)); };
    if (directory(9))
      die("la DLL usa TLS: ", path);

    const uint64_t delta = reinterpret_cast<uint64_t>(base_) - at<uint64_t>(opt, 24);
    const uint8_t* block = base_ + directory(5);
    for (const uint8_t* end = block + at<uint32_t>(opt, 112 + 8 * 5 + 4); block < end; block += at<uint32_t>(block, 4))
      for (uint32_t i = 8; i < at<uint32_t>(block, 4); i += 2) {
        const uint16_t r = at<uint16_t>(block, i);
        if (r >> 12 == 10) {
          uint8_t* where = base_ + at<uint32_t>(block, 0) + (r & 0xFFF);
          const uint64_t v = at<uint64_t>(where, 0) + delta;
          std::memcpy(where, &v, 8);
        } else if (r >> 12) {
          die("recolocación desconocida en ", path);
        }
      }

    for (const uint8_t* d = base_ + directory(1); at<uint32_t>(d, 12); d += 20)
      for (uint8_t* slot = base_ + at<uint32_t>(d, 16); at<uint64_t>(slot, 0); slot += 8) {
        void* f = function(reinterpret_cast<const char*>(base_ + at<uint64_t>(slot, 0) + 2));
        std::memcpy(slot, &f, 8);
      }
    exports_ = base_ + directory(0);
  }

  void* find(const char* name) const {
    for (uint32_t i = 0; i < at<uint32_t>(exports_, 24); ++i)
      if (std::strcmp(reinterpret_cast<const char*>(base_ + at<uint32_t>(base_ + at<uint32_t>(exports_, 32), 4 * i)), name) == 0)
        return base_ + at<uint32_t>(base_ + at<uint32_t>(exports_, 28),
                                    4 * at<uint16_t>(base_ + at<uint32_t>(exports_, 36), 2 * i));
    die("la DLL no tiene ", name);
  }

private:
  template <class T> static T at(const uint8_t* p, size_t offset) {
    T v;
    std::memcpy(&v, p + offset, sizeof v);
    return v;
  }
  [[noreturn]] static void die(const char* what, const char* name) {
    std::fprintf(stderr, "[verifica] %s%s\n", what, name);
    std::_Exit(2);
  }

  static MS_ABI double m_ceil(double x) { return std::ceil(x); }
  static MS_ABI double m_floor(double x) { return std::floor(x); }
  static MS_ABI double m_trunc(double x) { return std::trunc(x); }
  static MS_ABI double m_fmod(double x, double y) { return std::fmod(x, y); }
  static MS_ABI double m_fma(double x, double y, double z) { return std::fma(x, y, z); }
  static MS_ABI void* m_memcpy(void* a, const void* b, size_t n) { return std::memcpy(a, b, n); }
  static MS_ABI void* m_memset(void* a, int c, size_t n) { return std::memset(a, c, n); }
  static MS_ABI void missing() { die("la DLL ha llamado a una función de Windows que no se esperaba", ""); }

  // Estas operaciones tienen un único resultado correcto, así que da igual qué biblioteca las haga (cosas de Windows que
  // solo usa el arranque de la DLL: missing).
  static void* function(const std::string& name) {
    if (name == "ceil") return reinterpret_cast<void*>(&m_ceil);
    if (name == "floor") return reinterpret_cast<void*>(&m_floor);
    if (name == "trunc") return reinterpret_cast<void*>(&m_trunc);
    if (name == "fmod") return reinterpret_cast<void*>(&m_fmod);
    if (name == "fma") return reinterpret_cast<void*>(&m_fma);
    if (name == "memcpy") return reinterpret_cast<void*>(&m_memcpy);
    if (name == "memset") return reinterpret_cast<void*>(&m_memset);
    return reinterpret_cast<void*>(&missing);
  }

  uint8_t* base_ = nullptr;
  const uint8_t* exports_ = nullptr;
};
