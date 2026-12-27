// Tarjeta de memoria de la ranura A (docs/RUNTIME-NATIVO.md, 17.26): una imagen en memoria que el SDK
// traducido lee y escribe por segmentos, páginas y sectores, y una carpeta con un .gci por partida
// (cabecera de 64 bytes del directorio + bloques de 8 KiB, el formato de Dolphin).
//
// No depende del resto del runtime: la prueba tools/tarjeta/prueba.cpp la usa sola.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace gatcha {

class MemoryCard {
public:
  static constexpr uint32_t kSizeMbit = 16;       // Memory Card 251
  static constexpr uint32_t kSectorSize = 8192, kSegmentSize = 512, kPageSize = 128;
  static constexpr uint32_t kBlocks = (kSizeMbit << 20) / 8 / kSectorSize;  // 256, con los 5 del sistema
  static constexpr uint32_t kSystemBlocks = 5, kMaxFiles = 127, kEntrySize = 64;

  // Prepara una tarjeta formateada con los .gci del juego que haya en la carpeta (la crea si falta).
  // Falla si no se puede escribir en ella: sin tarjeta es mejor que perder una partida.
  bool open(const std::filesystem::path& folder, std::string& error);
  bool present() const { return !image_.empty(); }

  // Bloque de identificación, con el número de serie derivado del identificador de la SRAM como en
  // __CARDFormatRegionAsync: es lo que comprueba VerifyID (80220260-80220360).
  void write_id(std::span<const uint8_t> flash_id, uint16_t encoding);

  bool read(uint32_t addr, std::span<uint8_t> out) const;
  bool write(uint32_t addr, std::span<const uint8_t> in);
  bool erase_sector(uint32_t addr);

  // Lleva a la carpeta lo que haya cambiado. Solo con la tarjeta en reposo (sin operación en curso).
  bool dirty() const { return dirty_; }
  void sync();

  const std::vector<std::string>& log() const { return log_; }
  void clear_log() { log_.clear(); }
  size_t files() const { return saved_.size(); }

private:
  struct Saved {
    std::filesystem::path path;
    std::vector<uint8_t> gci;
  };
  using Key = std::array<uint8_t, 40>;  // juego, compañía y nombre del directorio

  uint8_t* block(uint32_t n) { return image_.data() + size_t(n) * kSectorSize; }
  const uint8_t* block(uint32_t n) const { return image_.data() + size_t(n) * kSectorSize; }
  // La copia válida más reciente del directorio (bloques 1 y 2) o de la FAT (3 y 4); nullptr si ninguna.
  const uint8_t* newest(uint32_t first, bool directory) const;
  bool write_file(const std::filesystem::path& path, const std::vector<uint8_t>& data);
  std::filesystem::path new_path(const Key& key) const;

  std::filesystem::path folder_;
  std::vector<uint8_t> image_;
  std::map<Key, Saved> saved_;
  std::vector<std::string> log_;
  bool dirty_ = false;
};

}  // namespace gatcha
