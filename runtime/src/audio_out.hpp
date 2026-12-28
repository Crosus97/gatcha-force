// Salida de sonido con SDL3 (docs/RUNTIME-NATIVO.md, 17.21). El hilo del juego deja un bloque cada
// 5 ms; el hilo de audio de SDL lo consume y lo convierte a la frecuencia de la tarjeta.
#pragma once

#include <cstdint>
#include <fstream>
#include <string>

struct SDL_AudioStream;

namespace gatcha {

class AudioOut {
public:
  static constexpr int kRate = 32000, kBlockFrames = 160;  // un bloque de AX: 5 ms
  // Colchón entre el juego y la tarjeta, y lo máximo que se deja crecer antes de tirar bloques.
  static constexpr double kTargetMs = 40.0, kMaxMs = 160.0;
  // Ajuste máximo de velocidad para seguir el reloj de la tarjeta: ±0,2 % (3,5 centésimas de semitono).
  static constexpr double kMaxAdjust = 0.002;

  // Abre el dispositivo por defecto. Sin tarjeta devuelve false y el juego sigue mudo.
  bool open(std::string& error);
  // Copia de lo que se envía, para las pruebas: s16 little-endian, estéreo, 32 kHz.
  bool dump_to(const std::string& path);
  // Un bloque tal como lo lee el DMA de AI: big-endian, derecha primero.
  void push(const uint8_t* block);
  void report() const;
  // Para y sigue sin perder lo que hay en la cola.
  void pause(bool paused);
  double level_ms() const { return level_ms_; }
  uint64_t underruns() const { return underruns_; }
  uint64_t dropped() const { return dropped_; }

private:
  void put_silence(double ms);

  SDL_AudioStream* stream_ = nullptr;
  std::ofstream dump_;
  bool started_ = false;
  double level_ms_ = kTargetMs;  // colchón, suavizado
  double ratio_ = 1.0;
  uint64_t blocks_ = 0, underruns_ = 0, dropped_ = 0;
  double min_ms_ = 1e9, max_ms_ = 0, sum_ms_ = 0, min_ratio_ = 1.0, max_ratio_ = 1.0;
};

}  // namespace gatcha
