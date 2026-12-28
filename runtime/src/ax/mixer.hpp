// SPDX-License-Identifier: GPL-2.0-or-later
// Mezclador nativo de AX (docs/RUNTIME-NATIVO.md, sección 7): las voces de AX en la RAM del juego y
// las muestras de ARAM → 5 ms de audio a 32 kHz. No hay DSP ni lista de órdenes.
//
// Los cálculos son los de Dolphin para el microcódigo 0xE2136399 (Core/HW/DSPHLE/UCodes/AX.cpp y
// AXVoice.h, Core/DSP/DSPAccelerator.cpp; GPL-2.0-or-later, "Dolphin Emulator Project"), en la
// versión de lib/ModernGekko/vendor/dolphin, y se comprueban muestra a muestra contra ella con
// tools/axprueba. Solo depende de la memoria que recibe: el runtime y la prueba usan este código.
#pragma once

#include <array>
#include <cstdint>

namespace gatcha::ax {

// 5 ms a 32 kHz, en bloques de 1 ms.
constexpr uint32_t kMillis = 5, kPerMs = 32, kSamples = kMillis * kPerMs;
constexpr uint32_t kVoices = 64, kVoiceSize = 0xF4;

struct Memory {
  uint8_t* ram = nullptr;  // MEM1, desde 0x80000000, big-endian
  uint32_t ram_size = 0;
  const uint8_t* aram = nullptr;
  uint32_t aram_size = 0;  // potencia de dos
};

// Lo que cambia de un ciclo a otro. Direcciones del juego.
struct Frame {
  uint32_t studio = 0;      // AXSPB: valor inicial y pendiente de cada canal (__AXPrintStudio)
  uint32_t voices = 0;      // primer bloque de voz (AXPB); los demás, por su campo next
  uint32_t surround = 0;    // 160 s32: entra el envolvente del ciclo anterior y sale el de este
  uint32_t output = 0;      // 160 parejas s16 (derecha, izquierda), lo que lee el DMA de AI
  bool compressor = false;
  uint16_t threshold = 0;   // compresor: nivel que lo dispara
  uint16_t release = 0;     // ciclos que tarda en soltar
  uint32_t ramps = 0;       // tabla de rampas (en los datos del DOL)
};

// Lo que el juego puede pedir y aquí no está hecho (Dolphin tampoco hace los retardos).
enum class Missing { kNone, kBadAddress, kTimeDelay, kPolyphase, kSampleFormat };
const char* missing_text(Missing m);

class Mixer {
public:
  // Mezcla un ciclo. Devuelve algo de lo que se haya pedido y no esté hecho; el resto se mezcla igual. De una voz o
  // unos cambios fuera de la memoria se salta solo eso. Sin canales o sin salida no escribe nada: `output` false.
  Missing mix(const Memory& memory, const Frame& frame);
  bool output() const { return output_; }
  // El compresor ha bajado el volumen en el último ciclo (lo usa la prueba).
  bool compressing() const { return compressing_; }

private:
  using Bus = std::array<int32_t, kSamples>;
  enum { kMainL, kMainR, kMainS, kAuxAL, kAuxAR, kAuxAS, kAuxBL, kAuxBR, kAuxBS, kBuses };
  std::array<Bus, kBuses> bus_{};
  uint32_t compressor_pos_ = 0;
  bool compressing_ = false;
  bool output_ = false;
};

}  // namespace gatcha::ax
