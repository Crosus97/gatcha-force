#include "texturas/generator.hpp"

#include "session_log.hpp"

#include <SDL3/SDL.h>

#include <cstdio>

namespace gatcha::hd {
namespace {
// En Linux, SIGTERM: acaba lo que tiene a medias. En Windows, SDL solo lo corta a la fuerza; cada fichero recibe su
// nombre cuando está entero, así que también se puede seguir después.
void stop(SDL_Process* process) {
#ifdef _WIN32
  const bool force = true;
#else
  const bool force = false;
#endif
  if (!SDL_KillProcess(process, force))
    std::fprintf(stderr, "[texturas] no se puede parar la generación: %s\n", SDL_GetError());
}
}  // namespace

Generator::~Generator() {
  if (process_) {
    stop(process_);
    SDL_DestroyProcess(process_);
  }
}

void Generator::find_program() {
  const char* base = SDL_GetBasePath();
#ifdef _WIN32
  const std::string path = std::string(base ? base : "") + "gatcha-texturas.exe";
#else
  const std::string path = std::string(base ? base : "") + "gatcha-texturas";
#endif
  program_ = SDL_GetPathInfo(path.c_str(), nullptr) ? path : "";
}

bool Generator::start(const std::string& iso, const std::string& folder, bool pbrify, unsigned scale) {
  if (running() || !available())
    return false;
  const std::string size = std::to_string(scale);
  const char* const args[] = {program_.c_str(), "genera",   iso.c_str(), folder.c_str(), "--modelo", pbrify ? "pbrify" : "mezcla",
                              "--escala",       size.c_str(), nullptr};
  const SDL_PropertiesID props = SDL_CreateProperties();
  SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, const_cast<char**>(const_cast<const char**>(args)));
  SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
  SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
  process_ = SDL_CreateProcessWithProperties(props);
  SDL_DestroyProperties(props);
  pending_.clear();
  done_ = total_ = 0;
  missing_mb_ = 0;
  cancelled_ = false;
  end_ = process_ ? End::None : End::Failed;
  if (!process_)
    std::fprintf(stderr, "[texturas] no arranca %s: %s\n", hide_user(program_).c_str(), hide_user(SDL_GetError()).c_str());
  return process_ != nullptr;
}

void Generator::cancel() {
  if (!process_ || cancelled_)
    return;
  cancelled_ = true;
  stop(process_);
}

void Generator::line(const std::string& text) {
  unsigned long a = 0, b = 0;
  if (std::sscanf(text.c_str(), "progreso %lu %lu", &a, &b) == 2) {
    done_ = a;
    total_ = b;
  } else if (std::sscanf(text.c_str(), "faltan_mb %lu", &a) == 1) {
    missing_mb_ = unsigned(a);
  } else if (!text.empty() && text[0] != '[') {  // entre corchetes, los datos de la gráfica que escribe ncnn
    std::printf("[texturas] %s\n", hide_user(text).c_str());
    std::fflush(stdout);
  }
}

bool Generator::update() {
  if (!process_)
    return false;
  int code = 0;
  const bool exited = SDL_WaitProcess(process_, false, &code);  // antes de leer: así no se pierde el final
  if (SDL_IOStream* out = SDL_GetProcessOutput(process_)) {
    char buffer[4096];
    for (size_t n; (n = SDL_ReadIO(out, buffer, sizeof buffer)) > 0;)
      pending_.append(buffer, n);
  }
  for (size_t end; (end = pending_.find('\n')) != std::string::npos; pending_.erase(0, end + 1))
    line(pending_.substr(0, end > 0 && pending_[end - 1] == '\r' ? end - 1 : end));
  if (!exited)
    return false;
  SDL_DestroyProcess(process_);
  process_ = nullptr;
  end_ = code == 0 ? End::Done : cancelled_ ? End::Cancelled : code == 4 ? End::NoGpu : code == 5 ? End::NoSpace : End::Failed;
  std::printf("[texturas] generación terminada con código %d\n", code);
  std::fflush(stdout);
  return true;
}

}  // namespace gatcha::hd
