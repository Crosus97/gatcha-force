// Lo que dice el manifiesto de un paquete de texturas HD. Sin aurora ni ncnn: lo usan el juego y las pruebas.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace gatcha::hd {

// Cambia si cambia la imagen que sale: los paquetes de antes se rehacen.
constexpr int kRecipe = 1;

struct PackInfo {
  bool found = false;     // hay un paquete de este disco
  bool complete = false;  // y está entero
  bool current = false;   // hecho con la receta de esta versión
  bool pbrify = false;    // modelo: solo PBRify; si no, la mezcla
  unsigned scale = 0;
  size_t done = 0;        // texturas hechas
};

PackInfo read_pack(const std::filesystem::path& folder, uint64_t disc_id);

}  // namespace gatcha::hd
