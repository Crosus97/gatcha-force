#include "session_log.hpp"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <vector>

namespace gatcha {
namespace {

namespace fs = std::filesystem;

constexpr char kUser[] = "<user>";

bool separator(char c) { return c == '/' || c == '\\'; }
char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
// ¿Está `what` en la posición `at`, sin mirar mayúsculas?
bool matches(std::string_view text, size_t at, std::string_view what) {
  return at + what.size() <= text.size() &&
         std::equal(what.begin(), what.end(), text.begin() + long(at), [](char a, char b) { return lower(a) == lower(b); });
}

// AAAA-MM-DD_HH-MM-SS, y quizá -2, -3...
bool session_name(const std::string& s) {
  constexpr std::string_view kShape = "0000-00-00_00-00-00";
  if (s.size() < kShape.size())
    return false;
  for (size_t i = 0; i < s.size(); ++i) {
    const bool digit = s[i] >= '0' && s[i] <= '9';
    if (i < kShape.size() ? (kShape[i] == '0' ? !digit : s[i] != kShape[i]) : i == kShape.size() ? s[i] != '-' : !digit)
      return false;
  }
  return s.size() != kShape.size() + 1;
}

}  // namespace

fs::path new_session_folder(const fs::path& logs, size_t keep) {
  std::error_code ec;
  fs::create_directories(logs, ec);
  std::vector<fs::path> old;
  for (fs::directory_iterator it(logs, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code ignored;
    const std::u8string name = it->path().filename().u8string();
    if (session_name(std::string(name.begin(), name.end())) && it->is_directory(ignored) && !it->is_symlink(ignored))
      old.push_back(it->path());
  }
  std::sort(old.begin(), old.end());  // la fecha va en el nombre
  for (size_t i = 0; i + keep <= old.size(); ++i) {
    for (const char* file : {"juego.log", "fallo.log", "rendimiento.csv"})
      fs::remove(old[i] / file, ec);
    fs::remove(old[i], ec);  // si el jugador ha dejado algo más, se queda
  }
  const std::time_t now = std::time(nullptr);
  std::tm t{};
#ifdef _WIN32
  localtime_s(&t, &now);
#else
  localtime_r(&now, &t);
#endif
  char date[32];
  std::strftime(date, sizeof date, "%Y-%m-%d_%H-%M-%S", &t);
  for (int n = 1; n < 100; ++n) {  // dos sesiones en el mismo segundo
    const fs::path folder = logs / (n == 1 ? std::string(date) : std::string(date) + "-" + std::to_string(n));
    if (fs::create_directory(folder, ec))
      return folder;
    if (ec)
      break;
  }
  return {};
}

std::string hide_user(std::string_view text, std::string_view name) {
  const auto ends = [&](size_t i) { return i >= text.size() || separator(text[i]) || std::string_view(" \t\r\n\"'»:;,)").find(text[i]) != std::string_view::npos; };
  std::string out;
  out.reserve(text.size());
  for (size_t i = 0; i < text.size();) {
    if (!separator(text[i])) {
      out += text[i++];
      continue;
    }
    // La carpeta del jugador, sea quien sea: el nombre acaba en la siguiente barra, o en un espacio si no hay más barras.
    size_t start = 0;
    for (const std::string_view home : {"users", "home"})
      if (matches(text, i + 1, home) && i + 1 + home.size() < text.size() && separator(text[i + 1 + home.size()]))
        start = i + 2 + home.size();
    while (start && start < text.size() && separator(text[start]))  // barras dobles
      ++start;
    if (start && start < text.size()) {
      // Lo que no puede llevar un nombre de usuario de Windows; espacios y apóstrofos, sí.
      const size_t line = std::min(text.find_first_of("\r\n\":;,|<>", start), text.size());
      size_t end = std::min(text.find_first_of("/\\", start), text.size());
      if (end >= line)
        end = std::min(text.find_first_of(" \t:;,)'", start), line);
      if (end > start) {
        out.append(text, i, start - i).append(kUser);
        i = end;
        continue;
      }
    }
    // Su nombre como carpeta en cualquier otro sitio: D:\nombre\..., /run/media/nombre/...
    out += text[i++];
    if (name.size() > 1 && matches(text, i, name) && ends(i + name.size())) {
      out += kUser;
      i += name.size();
    }
  }
  return out;
}

std::string hide_user(std::string_view text) {
  static const std::string name = [] {
#ifdef _WIN32
    const char* vars[] = {"USERNAME"};
#else
    const char* vars[] = {"USER", "LOGNAME"};
#endif
    for (const char* v : vars)
      if (const char* s = std::getenv(v); s && *s)
        return std::string(s);
    return std::string();
  }();
  return hide_user(text, name);
}

}  // namespace gatcha
