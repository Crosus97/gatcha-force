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

  // Copia a la carpeta las partidas de Gotcha Force de un .gci o de una imagen de tarjeta .raw de
  // Dolphin (de las de otros juegos no se hace caso). `source` solo se lee. Si la carpeta ya tiene esa
  // partida, la anterior pasa a sustituidas/ con la fecha. Antes de open(). Devuelve cuántas.
  static size_t import(const std::filesystem::path& folder, const std::filesystem::path& source,
                       std::vector<std::string>& log, std::string& error);
  // Lo mismo, sin que nadie lo pida: solo si la carpeta no tiene ni ha tenido partidas (ni borradas ni
  // sustituidas) y hay una tarjeta MemoryCardA*.raw en ella o en `raw_folder`.
  static void import_found(const std::filesystem::path& folder, const std::filesystem::path& raw_folder,
                           std::vector<std::string>& log);

  // Bloque de identificación, con el número de serie derivado del identificador de la SRAM como en
  // __CARDFormatRegionAsync: es lo que comprueba VerifyID (80220260-80220360).
  void write_id(std::span<const uint8_t> flash_id, uint16_t encoding);

  bool read(uint32_t addr, std::span<uint8_t> out) const;
  bool write(uint32_t addr, std::span<const uint8_t> in);
  bool erase_sector(uint32_t addr);

  // Lleva a la carpeta lo que haya cambiado. Solo con la tarjeta en reposo (sin operación en curso).
  bool dirty() const { return dirty_; }
  void sync();
  // Por qué no ha llegado a la carpeta lo último. Se vuelve a intentar con la siguiente escritura y al cerrar.
  enum class Failure { None, Write, Contents };
  Failure failure() const { return failure_; }
  bool pending() const { return dirty_ && failure_ == Failure::None; }

  // La misma carpeta otra vez, si la primera no se pudo usar.
  bool reopen(std::string& error) { return !folder_.empty() && open(std::filesystem::path(folder_), error); }
  std::string folder_text() const;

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
  static bool write_file(const std::filesystem::path& path, const std::vector<uint8_t>& data);
  static Key key_of(const uint8_t* entry);
  static std::filesystem::path new_path(const std::filesystem::path& folder, const Key& key);

  std::filesystem::path folder_;
  std::vector<uint8_t> image_;
  std::map<Key, Saved> saved_;
  std::vector<std::string> log_;
  bool dirty_ = false;
  Failure failure_ = Failure::None;
};

}  // namespace gatcha
