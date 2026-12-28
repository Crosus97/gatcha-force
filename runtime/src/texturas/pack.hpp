// Carga en el juego las texturas que ha hecho gatcha-texturas (docs/TEXTURAS-HD.md, fase 3). Todo desde el hilo
// principal, entre fotogramas: aurora las lee del disco en sus hilos y dibuja la original mientras tanto.
#pragma once

#include <dolphin/gx.h>  // antes: aurora/texture.hpp usa sus tipos

#include "texturas/manifest.hpp"

#include <aurora/texture.hpp>

#include <filesystem>
#include <string>

namespace gatcha::hd {

class Pack {
public:
  // Memoria gráfica que pueden ocupar. Un combate usa unos 40 MB a x4; al pasarse salen las que hace más que no se usan.
  static constexpr uint64_t kDefaultBudget = 512ull << 20;

  void open(const std::filesystem::path& folder, uint64_t disc_id);
  // Vuelve a leer el manifiesto: al abrir y al acabar de generar. No carga nada.
  void refresh() { info_ = read_pack(folder_, disc_id_); }
  const PackInfo& info() const { return info_; }
  bool enabled() const { return enabled_; }
  // Se puede cambiar con el juego en marcha. Solo pone un paquete entero.
  void enable(bool on);
  // Una línea en el registro si ha cambiado lo que hay cargado.
  void report();

private:
  std::filesystem::path folder_;
  uint64_t disc_id_ = 0;
  PackInfo info_;
  aurora::texture::ReplacementGroup group_;
  bool enabled_ = false;
  uint64_t reported_ = 0;
};

}  // namespace gatcha::hd
