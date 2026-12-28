// Texturas de la ISO del jugador (docs/TEXTURAS-HD.md, fase 1): las busca en afs_data.afs y las decodifica.
// El formato de los paquetes, los TPL y los HSD, en docs/ANALISIS.md. En Python: tools/afs.py y tools/texturas.py.
#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace gatcha {
class Disc;
}

namespace gatcha::hd {

enum class Kind : uint8_t {
  Art,   // dibujos, escenarios, modelos y miniaturas: las que se amplían
  Text,  // C4 e IA4 que cubre el escalador de textos
  Mask,  // I4 e I8 (humo y brillos): se quedan como están
};

struct Texture {
  std::string name;  // como en Dolphin, sin extensión: tex1_{ancho}x{alto}[_m]_{huella}[_{paleta}]_{formato}
  uint16_t width = 0, height = 0;
  uint8_t format = 0;                // formato GX
  uint8_t mips = 1;
  uint8_t wrap_s = 0, wrap_t = 0;    // 0: se corta; 1: se repite; 2: en espejo
  Kind kind = Kind::Art;
  uint16_t entry = 0;                // entrada de afs_data.afs donde sale por primera vez
  uint32_t uses = 1;
  std::vector<uint8_t> data;         // datos GX del nivel 0
  std::vector<uint8_t> palette;      // paleta entera (vacía si no tiene)
  uint8_t palette_format = 0;
};

// Descomprime un paquete. Devuelve los bytes leídos, o 0 si no es un flujo completo.
size_t unpack(std::span<const uint8_t> in, std::vector<uint8_t>& out);

// Todas las texturas distintas del disco, en el orden de afs_data.afs. `progress` recibe entradas leídas y totales
// (desde este hilo) y devuelve false para cancelar. Lista vacía y `error` si algo falla.
std::vector<Texture> extract(const Disc& disc, unsigned threads, const std::function<bool(size_t, size_t)>& progress,
                             std::string& error);

// Decodifica a RGBA8, fila a fila.
std::vector<uint8_t> decode(const Texture& texture);

}  // namespace gatcha::hd
