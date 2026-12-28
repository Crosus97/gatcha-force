#include "disc.hpp"

#include <nod.h>

#include <cstring>

namespace gatcha {
namespace {

std::string nod_error(const char* what) {
  const char* msg = nod_error_message();
  return std::string(what) + (msg ? std::string(": ") + msg : std::string());
}

std::span<const uint8_t> blob(const NodBlob& b) { return {b.data, b.data ? b.size : 0}; }

}  // namespace

Disc::~Disc() {
  nod_free(partition_);
  nod_free(disc_);
}

bool Disc::open(const std::string& path, std::string& error) {
  if (nod_disc_open(path.c_str(), nullptr, &disc_) != NOD_RESULT_OK) {
    error = nod_error(("no se puede abrir el disco " + path).c_str());
    return false;
  }
  if (nod_disc_open_partition_kind(disc_, NOD_PARTITION_KIND_DATA, nullptr, &partition_) != NOD_RESULT_OK) {
    error = nod_error("no se puede abrir la partición de datos");
    return false;
  }
  if (nod_partition_is_wii(partition_)) {
    error = "es un disco de Wii; hace falta el de Gotcha Force (GG4E08)";
    return false;
  }
  NodPartitionMeta meta{};
  if (nod_partition_meta(partition_, &meta) != NOD_RESULT_OK) {
    error = nod_error("no se pueden leer boot.bin, bi2.bin, main.dol y fst.bin");
    return false;
  }
  boot_ = blob(meta.raw_boot);
  bi2_ = blob(meta.raw_bi2);
  dol_ = blob(meta.raw_dol);
  fst_ = blob(meta.raw_fst);
  // Ficheros de la FST (formato del disco de GameCube: entradas de 12 bytes, la primera es la
  // raíz y su tercer campo es el número de entradas; después, la tabla de nombres). Solo para
  // nombrar las lecturas en el registro; los directorios no se recorren porque no hacen falta.
  if (fst_.size() >= 12) {
    auto be32 = [&](size_t o) {
      return uint32_t(fst_[o]) << 24 | uint32_t(fst_[o + 1]) << 16 | uint32_t(fst_[o + 2]) << 8 | fst_[o + 3];
    };
    const uint32_t count = be32(8);
    const size_t names = size_t(count) * 12;
    for (uint32_t i = 1; i < count && names <= fst_.size() && (i + 1) * 12 <= fst_.size(); ++i) {
      if (fst_[i * 12] != 0)
        continue;  // directorio
      const uint32_t name_off = be32(i * 12) & 0xFFFFFFu;
      std::string name;
      for (size_t c = names + name_off; c < fst_.size() && fst_[c]; ++c)
        name += char(fst_[c]);
      files_.push_back({be32(i * 12 + 4), be32(i * 12 + 8), std::move(name)});
    }
  }
  if (boot_.size() < 0x440 || bi2_.size() < 0x2000 || dol_.size() < 0x100 || fst_.empty()) {
    error = "faltan datos de la partición (boot.bin, bi2.bin, main.dol o fst.bin)";
    return false;
  }
  if (std::memcmp(boot_.data(), kDiscId, 6) != 0) {
    error = "el disco es " + std::string(reinterpret_cast<const char*>(boot_.data()), 6) +
            ", no Gotcha Force (" + kDiscId + ")";
    return false;
  }
  return true;
}

bool Disc::read(uint64_t offset, std::vector<uint8_t>& out, std::string& error) const {
  if (nod_seek(partition_, int64_t(offset), 0) != int64_t(offset)) {
    error = nod_error("no se puede posicionar en el disco");
    return false;
  }
  size_t done = 0;
  while (done < out.size()) {
    const int64_t n = nod_read(partition_, out.data() + done, out.size() - done);
    if (n <= 0) {
      error = n == 0 ? std::string("fin del disco antes de tiempo") : nod_error("error leyendo el disco");
      return false;
    }
    done += size_t(n);
  }
  return true;
}

const Disc::FstFile* Disc::file_at(uint64_t offset) const {
  for (const FstFile& f : files_)
    if (offset >= f.start && offset < uint64_t(f.start) + f.size)
      return &f;
  return nullptr;
}

bool Disc::find(const std::string& name, uint64_t& start, uint64_t& size) const {
  for (const FstFile& f : files_)
    if (f.name == name) {
      start = f.start;
      size = f.size;
      return true;
    }
  return false;
}

std::string Disc::name_at(uint64_t offset) const {
  const FstFile* f = file_at(offset);
  return f ? f->name : std::string("?");
}

uint64_t Disc::file_start(uint64_t offset) const {
  const FstFile* f = file_at(offset);
  return f ? f->start : 0;
}

}  // namespace gatcha
