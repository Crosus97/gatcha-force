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

}  // namespace gatcha
