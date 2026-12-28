// Disco del jugador leído con nod (docs/RUNTIME-NATIVO.md, 17). Solo GameCube, solo GG4E08.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

struct NodHandle;

namespace gatcha {

inline constexpr char kDiscId[] = "GG4E08";

class Disc {
public:
  Disc() = default;
  Disc(const Disc&) = delete;
  Disc& operator=(const Disc&) = delete;
  ~Disc();

  // Abre la imagen (ISO, RVZ, GCZ… lo que lea nod) y comprueba que es GG4E08.
  // Devuelve false con el motivo en `error`.
  bool open(const std::string& path, std::string& error);

  // Blobs que nod lee de la partición de datos. Válidos mientras el disco esté abierto.
  std::span<const uint8_t> boot() const { return boot_; }  // boot.bin, 0x440 bytes
  std::span<const uint8_t> bi2() const { return bi2_; }    // bi2.bin, 0x2000 bytes
  std::span<const uint8_t> dol() const { return dol_; }    // main.dol
  std::span<const uint8_t> fst() const { return fst_; }    // fst.bin

  // Lee out.size() bytes desde un desplazamiento de la partición de datos (en GameCube, el
  // disco entero).
  bool read(uint64_t offset, std::vector<uint8_t>& out, std::string& error) const;

  // Busca un fichero de la FST por su nombre, sin carpeta.
  bool find(const std::string& name, uint64_t& start, uint64_t& size) const;

  // Fichero de la FST que contiene un desplazamiento del disco (para el registro de lecturas):
  // su nombre (o "?" si no es de ningún fichero) y dónde empieza.
  std::string name_at(uint64_t offset) const;
  uint64_t file_start(uint64_t offset) const;

private:
  struct FstFile {
    uint32_t start, size;
    std::string name;
  };
  const FstFile* file_at(uint64_t offset) const;
  std::vector<FstFile> files_;

  NodHandle* disc_ = nullptr;
  NodHandle* partition_ = nullptr;
  std::span<const uint8_t> boot_, bi2_, dol_, fst_;
};

// FNV-1a de 64 bits: identifica el main.dol con el que se generó el módulo.
inline uint64_t fnv1a64(std::span<const uint8_t> data) {
  uint64_t h = 0xCBF29CE484222325ull;
  for (uint8_t b : data) {
    h ^= b;
    h *= 0x100000001B3ull;
  }
  return h;
}

}  // namespace gatcha
