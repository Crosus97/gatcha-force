// Vídeo del opening sin líneas de entrelazado (docs/RUNTIME-NATIVO.md, 17.39; #22). El vídeo es animación de 24
// imágenes por segundo pasada a 30 mezclando campos: en parte de los cuadros, las líneas pares son de una imagen y
// las impares, de otra. Las impares que faltan están en el cuadro anterior.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace gatcha {

class VideoFields {
public:
  enum class Result { Kept, Woven, Blended };
  // `luma`: textura I8 de GX (bloques de 8x4) recién convertida, de ancho múltiplo de 16. La corrige en su sitio.
  Result fix(uint8_t* luma, uint32_t width, uint32_t height);

private:
  std::vector<uint8_t> now_, previous_, out_;  // por líneas, como salen del vídeo
  uint32_t width_ = 0, height_ = 0;
  uint64_t last_ = 0;  // píxeles peinados que quedaron en el cuadro anterior
};

}  // namespace gatcha
