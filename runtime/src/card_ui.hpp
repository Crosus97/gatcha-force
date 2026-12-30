// Icono y ventanas de la tarjeta de memoria (docs/MENU-AJUSTES.md, «Fase 1»). El hilo del juego dice qué toca enseñar
// (sdk/cardui.cpp) y el principal lo dibuja con ImGui.
#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>

struct ImFont;

namespace gatcha {

class CardUi {
public:
  // ---- Hilo del juego ----
  void busy(bool on);  // icono; al quitarlo aguanta hasta que se haya visto un rato
  // Ventana con el mensaje `message` del juego. `folder`: carpeta de las partidas, si el problema es no poder usarla.
  void open(int message, uint32_t slot, const std::string& folder);
  static constexpr size_t kMaxOptions = 4;
  struct Options {
    std::array<uint8_t, kMaxOptions> text{};  // números de texto del juego
    int count = 0, cursor = 0;
    bool chosen = false;
  };
  void options(const Options& options);
  void close();

  // ---- Hilo principal ----
  void load_font();  // desde el aviso de aurora que carga las fuentes de ImGui
  // Entre aurora_begin_frame y aurora_end_frame.
  void draw();

private:
  using Clock = std::chrono::steady_clock;
  std::mutex mutex_;
  bool busy_ = false;
  Clock::time_point busy_since_{}, busy_until_{};
  struct Window {
    int message = -1;  // -1: cerrada
    uint32_t slot = 0;
    std::string folder;
    Options options;
  } window_;
  ImFont* font_ = nullptr;
};

}  // namespace gatcha
