// Aviso de la versión de Windows (docs/WINDOWS.md, apartado 16): en desarrollo, dónde contar los fallos y dónde están los
// registros. Solo se compila en Windows. Todo desde el hilo principal.
#pragma once

#include <chrono>
#include <string>
#include <string_view>

struct ImFont;
union SDL_Event;

namespace gatcha {

class Notice {
public:
  // `language`: es, en, ja, fr, de, it, pt, zh, ko o ru; vacío, el de Windows. `logs`: la carpeta de registros; vacía si no se sabe.
  void prepare(std::string_view language, const std::string& logs);
  // Desde el aviso de aurora que carga las fuentes de ImGui. `title` y `text`: las que lleva el juego. Para japonés, chino,
  // coreano y ruso se lee una de Windows; si no está, el aviso sale en inglés.
  void load_font(ImFont* title);
  void open();
  bool visible() const { return visible_; }
  // ¿Es un botón del mando, una tecla o un clic? Si lo es, cierra el aviso.
  bool event(const SDL_Event& event);
  // Dibuja con ImGui: entre aurora_begin_frame y aurora_end_frame. Tapa toda la ventana.
  void draw() const;

private:
  size_t language_ = 0;
  std::string folder_;
  ImFont *title_ = nullptr, *text_ = nullptr;
  bool visible_ = false;
  std::chrono::steady_clock::time_point since_{};
};

}  // namespace gatcha
