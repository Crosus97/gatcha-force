#include "memory_card.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>

namespace fs = std::filesystem;

namespace gatcha {
namespace {

// Entrada del directorio (CARDDir en card.h de aurora): juego 0x00, compañía 0x04, nombre 0x08 (32),
// permisos 0x34, primer bloque 0x36, bloques 0x38.
constexpr size_t kFirstBlock = 0x36, kLength = 0x38;
constexpr char kGame[] = "GG4E08";  // identificador del disco: juego (4) y compañía (2)
constexpr uint32_t kChecked = MemoryCard::kSectorSize - 4;  // lo que cubre la suma del directorio y la FAT
constexpr uint32_t kDirCode = 0x1FFA, kDirSum = 0x1FFC;     // código de actualización y sumas del directorio

uint16_t be16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
void put16(uint8_t* p, uint32_t v) {
  p[0] = uint8_t(v >> 8);
  p[1] = uint8_t(v);
}
void put32(uint8_t* p, uint32_t v) {
  put16(p, v >> 16);
  put16(p + 2, v);
}

// __CARDCheckSum (8021FF50): suma de palabras de 16 bits y de sus complementos; 0xFFFF pasa a 0.
void checksum(const uint8_t* p, uint32_t length, uint8_t* out) {
  uint16_t sum = 0, inv = 0;
  for (uint32_t i = 0; i < length; i += 2) {
    sum = uint16_t(sum + be16(p + i));
    inv = uint16_t(inv + uint16_t(~be16(p + i)));
  }
  put16(out, sum == 0xFFFF ? 0 : sum);
  put16(out + 2, inv == 0xFFFF ? 0 : inv);
}

std::string utf8(const fs::path& p) {
  const auto s = p.u8string();
  return {reinterpret_cast<const char*>(s.data()), s.size()};
}

}  // namespace

bool MemoryCard::open(const fs::path& folder, std::string& error) {
  image_.clear();
  saved_.clear();
  dirty_ = false;
  folder_ = folder;
  std::error_code ec;
  fs::create_directories(folder_, ec);
  const fs::path probe = folder_ / "escritura.tmp";
  if (!write_file(probe, {0})) {
    error = "no se puede escribir en " + utf8(folder_);
    return false;
  }
  fs::remove(probe, ec);

  std::vector<fs::path> paths;
  for (fs::directory_iterator it(folder_, ec), end; !ec && it != end; it.increment(ec))
    if (it->path().extension() == ".gci")
      paths.push_back(it->path());
  if (ec) {
    error = "no se puede leer " + utf8(folder_) + ": " + ec.message();
    return false;
  }
  std::sort(paths.begin(), paths.end());

  // Tarjeta recién formateada (__CARDFormatRegionAsync, 80221F40-80222004): directorio a 0xFF y FAT a 0.
  image_.assign(size_t(kBlocks) * kSectorSize, 0xFF);
  std::vector<uint8_t> dir(kSectorSize, 0xFF), fat(kSectorSize, 0);
  uint32_t next = kSystemBlocks, count = 0;
  for (const fs::path& path : paths) {
    std::ifstream f(path, std::ios::binary);
    std::vector<uint8_t> gci((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    const std::string name = utf8(path.filename());
    if (gci.size() < kEntrySize || std::memcmp(gci.data(), kGame, 6) != 0) {
      log_.push_back(name + ": no es una partida de " + kGame + ", se ignora");
      continue;
    }
    const uint32_t blocks = be16(&gci[kLength]);
    if (blocks == 0 || gci.size() != kEntrySize + size_t(blocks) * kSectorSize) {
      log_.push_back(name + ": tamaño incorrecto, se ignora");
      continue;
    }
    Key key{};
    std::copy_n(gci.begin(), key.size(), key.begin());
    key[6] = key[7] = 0;  // relleno y formato del icono: no identifican la partida
    if (saved_.count(key)) {
      log_.push_back(name + ": repite una partida ya cargada, se ignora");
      continue;
    }
    if (count == kMaxFiles || next + blocks > kBlocks) {
      log_.push_back(name + ": no cabe en la tarjeta, se ignora");
      continue;
    }
    put16(&gci[kFirstBlock], next);
    std::copy_n(gci.begin(), kEntrySize, dir.begin() + size_t(count++) * kEntrySize);
    std::copy(gci.begin() + kEntrySize, gci.end(), block(next));
    for (uint32_t i = 0; i < blocks; ++i)
      put16(&fat[(next + i) * 2], i + 1 < blocks ? next + i + 1 : 0xFFFF);
    next += blocks;
    saved_.emplace(key, Saved{path, std::move(gci)});
  }
  put16(&fat[6], kBlocks - next);
  put16(&fat[8], next - 1);  // último bloque repartido
  for (uint32_t copy = 0; copy < 2; ++copy) {
    put16(&dir[kDirCode], copy);
    checksum(dir.data(), kChecked, &dir[kDirSum]);
    std::copy(dir.begin(), dir.end(), block(1 + copy));
    put16(&fat[4], copy);
    checksum(&fat[4], kChecked, fat.data());
    std::copy(fat.begin(), fat.end(), block(3 + copy));
  }
  return true;
}

void MemoryCard::write_id(std::span<const uint8_t> flash_id, uint16_t encoding) {
  uint8_t* id = block(0);
  std::memset(id, 0xFF, kSectorSize);
  // Fecha de formato fija: el número de serie es siempre el mismo.
  constexpr uint64_t kFormatTime = 0x0000000047474634ull;
  int64_t rand = int64_t(kFormatTime);
  const auto step = [&rand] { rand = int64_t(uint64_t(rand) * 1103515245u + 12345u) >> 16; };
  for (size_t i = 0; i < 12; ++i) {
    step();
    id[i] = uint8_t(uint64_t(rand) + flash_id[i]);
    step();
    rand &= 0x7FFF;
  }
  put32(id + 12, uint32_t(kFormatTime >> 32));
  put32(id + 16, uint32_t(kFormatTime));
  put32(id + 20, 0);  // desfase del reloj
  put32(id + 24, 0);  // idioma
  put32(id + 28, 0);  // estado de la salida de vídeo
  put16(id + 32, 0);  // dispositivo
  put16(id + 34, kSizeMbit);
  put16(id + 36, encoding);
  checksum(id, 508, id + 508);
}

bool MemoryCard::read(uint32_t addr, std::span<uint8_t> out) const {
  if (addr > image_.size() || out.size() > image_.size() - addr)
    return false;
  std::copy_n(image_.begin() + addr, out.size(), out.begin());
  return true;
}

bool MemoryCard::write(uint32_t addr, std::span<const uint8_t> in) {
  if (addr > image_.size() || in.size() > image_.size() - addr)
    return false;
  std::copy(in.begin(), in.end(), image_.begin() + addr);
  dirty_ = true;
  return true;
}

bool MemoryCard::erase_sector(uint32_t addr) {
  if (addr % kSectorSize != 0 || addr >= image_.size())
    return false;
  std::fill_n(image_.begin() + addr, kSectorSize, uint8_t(0xFF));
  dirty_ = true;
  return true;
}

const uint8_t* MemoryCard::newest(uint32_t first, bool directory) const {
  const uint8_t* best = nullptr;
  int best_code = 0;
  for (uint32_t n = first; n < first + 2; ++n) {
    const uint8_t* b = block(n);
    uint8_t sum[4];
    checksum(directory ? b : b + 4, kChecked, sum);
    if (std::memcmp(sum, directory ? b + kDirSum : b, 4) != 0)
      continue;
    const int code = int16_t(be16(directory ? b + kDirCode : b + 4));
    if (!best || code > best_code) {
      best = b;
      best_code = code;
    }
  }
  return best;
}

bool MemoryCard::write_file(const fs::path& path, const std::vector<uint8_t>& data) {
  // Entero en un fichero aparte y después se cambia el nombre: un corte no deja una partida a medias.
  fs::path tmp = path;
  tmp += ".nuevo";
  std::error_code ec;
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    f.flush();
    if (!f) {
      f.close();
      fs::remove(tmp, ec);
      return false;
    }
  }
  fs::rename(tmp, path, ec);
  return !ec;
}

fs::path MemoryCard::new_path(const Key& key) const {
  std::string name = "08-GG4E-";
  for (size_t i = 8; i < key.size() && key[i] != 0; ++i) {
    const char c = char(key[i]);
    name += c > 32 && c < 127 && !std::strchr("<>:\"/\\|?*", c) ? c : '_';
  }
  fs::path path = folder_ / (name + ".gci");
  std::error_code ec;
  for (int n = 2; fs::exists(path, ec); ++n)  // ocupado por un fichero que no se pudo cargar: no se toca
    path = folder_ / (name + "-" + std::to_string(n) + ".gci");
  return path;
}

void MemoryCard::sync() {
  dirty_ = false;
  const uint8_t* dir = newest(1, true);
  const uint8_t* fat = newest(3, false);
  if (!dir || !fat) {
    log_.push_back("directorio o FAT sin copia válida: no se guarda nada en la carpeta");
    return;
  }
  std::set<Key> seen;
  bool broken = false;
  for (uint32_t i = 0; i < kMaxFiles; ++i) {
    const uint8_t* e = dir + i * kEntrySize;
    if (e[0] == 0xFF)
      continue;
    Key key{};
    std::copy_n(e, key.size(), key.begin());
    key[6] = key[7] = 0;
    seen.insert(key);
    const uint32_t blocks = be16(e + kLength);
    std::vector<uint8_t> gci(e, e + kEntrySize);
    uint32_t b = be16(e + kFirstBlock), n = 0;
    for (; n < blocks && b >= kSystemBlocks && b < kBlocks; ++n) {
      gci.insert(gci.end(), block(b), block(b) + kSectorSize);
      b = be16(fat + b * 2);
    }
    if (n != blocks || blocks == 0) {
      broken = true;
      log_.push_back("una partida tiene la cadena de bloques rota: no se guarda");
      continue;
    }
    const auto it = saved_.find(key);
    if (it != saved_.end() && it->second.gci == gci)
      continue;
    const fs::path path = it != saved_.end() ? it->second.path : new_path(key);
    if (!write_file(path, gci)) {
      dirty_ = true;  // se vuelve a intentar con la siguiente escritura y al cerrar
      log_.push_back("ERROR: no se ha podido escribir " + utf8(path));
      continue;
    }
    log_.push_back("guardada " + utf8(path.filename()) + " (" + std::to_string(blocks) + " bloques)");
    saved_[key] = Saved{path, std::move(gci)};
  }
  if (broken)
    return;
  // Las partidas borradas por el juego se apartan, no se destruyen.
  for (auto it = saved_.begin(); it != saved_.end();) {
    if (seen.count(it->first)) {
      ++it;
      continue;
    }
    std::error_code ec;
    fs::create_directories(folder_ / "borradas", ec);
    fs::rename(it->second.path, folder_ / "borradas" / it->second.path.filename(), ec);
    log_.push_back((ec ? "ERROR: no se ha podido apartar " : "borrada (queda en borradas/) ") +
                   utf8(it->second.path.filename()));
    it = saved_.erase(it);
  }
}

}  // namespace gatcha
