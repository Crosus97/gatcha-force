// Datos en pantalla y registro de rendimiento (docs/RUNTIME-NATIVO.md, 17.28). Todo se llama desde el
// hilo principal; lo que viene del hilo del juego llega en atómicos (Guest::live).
#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>

struct ImDrawList;
struct ImFont;

namespace gatcha {

// Lo que deja el hilo del juego una vez por fotograma.
struct OsdGame {
  double work_ms = 0;   // trabajo del hilo del juego (lo que no ha dormido)
  double sound_ms = 0;  // colchón de sonido
  uint64_t cuts = 0, dropped = 0;
};

// Icono «Preparando gráficos», abajo a la derecha. `phase` (0-1) es la vuelta de la rueda. aurora lo
// pone sobre el último fotograma mientras espera a que se compile un shader (patches/aurora).
void draw_pipeline_notice(ImDrawList& list, float width, float height, float phase);

class Osd {
public:
  bool visible = false;

  // Abre registro-FECHA.csv en la carpeta y conserva los diez más recientes.
  bool log_to(const std::filesystem::path& folder);
  // Lo mismo, en ese fichero.
  bool log_file(const std::filesystem::path& file);
  // Un fotograma del juego presentado: `aurora_ms`, trabajo de dibujo; `pipelines`, shaders creados
  // desde el arranque.
  void frame(double aurora_ms, uint32_t pipelines, const OsdGame& game);
  // El juego sigue tras una pausa: el rato parado no cuenta como un tirón.
  void resume();
  // Dibuja con ImGui: entre aurora_begin_frame y aurora_end_frame.
  void draw() const;
  // Solo el contador, en la misma esquina.
  void draw_fps(ImFont* font) const;

private:
  using Clock = std::chrono::steady_clock;
  double fps() const;
  void second(Clock::time_point now);
  void sample_cpu(double elapsed_s);

  static constexpr size_t kHistory = 180;
  std::array<float, kHistory> history_{};
  size_t head_ = 0;
  Clock::time_point last_{}, second_start_{};
  double average_ms_ = 16.7;

  // Acumulado del segundo en curso.
  struct Sum {
    uint32_t frames = 0, shaders = 0, hitches = 0;
    double ms = 0, ms_max = 0, work = 0, work_max = 0, aurora = 0, aurora_max = 0, sound_min = 1e9;
    std::string cause;
  } now_, shown_;
  OsdGame game_;
  uint32_t pipelines_ = 0;
  double cpu_system_ = -1, cpu_process_ = -1, ghz_ = 0;  // % del equipo, % de un núcleo, GHz (0: no se sabe)
  uint64_t system_busy_ = 0, system_total_ = 0;
  double process_s_ = 0;
  // Último tirón.
  double hitch_ms_ = 0;
  std::string hitch_cause_;
  Clock::time_point hitch_at_{};
  std::ofstream log_;
};

}  // namespace gatcha
