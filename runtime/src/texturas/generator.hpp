// Lanza gatcha-texturas desde el juego y sigue su progreso (docs/TEXTURAS-HD.md, fase 4). Todo desde el hilo principal.
#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

struct SDL_Process;

namespace gatcha::hd {

class Generator {
public:
  enum class End { None, Done, Cancelled, NoGpu, NoSpace, Failed };

  ~Generator();
  // El programa que está junto al juego. Sin él no se puede generar.
  void find_program();
  bool available() const { return !program_.empty(); }

  bool start(const std::string& iso, const std::string& folder, bool pbrify, unsigned scale);
  void cancel();
  // En cada vuelta de la ventana. Devuelve true cuando acaba, una sola vez; el motivo queda en end().
  bool update();

  bool running() const { return process_ != nullptr; }
  End end() const { return end_; }
  size_t done() const { return done_; }
  size_t total() const { return total_; }
  unsigned missing_mb() const { return missing_mb_; }  // con End::NoSpace

private:
  void line(const std::string& text);

  std::string program_, pending_;
  SDL_Process* process_ = nullptr;
  bool cancelled_ = false;
  End end_ = End::None;
  size_t done_ = 0, total_ = 0;
  unsigned missing_mb_ = 0;
};

}  // namespace gatcha::hd
