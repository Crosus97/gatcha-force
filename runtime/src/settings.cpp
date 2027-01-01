#include "settings.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iterator>
#include <system_error>

namespace fs = std::filesystem;

namespace gatcha {
namespace {

constexpr size_t kMaxSize = 64 * 1024;

std::string_view trim(std::string_view s) {
  const size_t a = s.find_first_not_of(" \t\r");
  return a == std::string_view::npos ? std::string_view{} : s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
}

enum class Read { kOk, kMissing, kFailed };

// Líneas sin su '\n'; si el fichero usa CRLF, conservan el '\r'.
Read read_lines(const fs::path& file, std::vector<std::string>& lines, std::string& error) {
  std::error_code ec;
  if (!fs::exists(file, ec) && !ec)
    return Read::kMissing;
  std::ifstream in(file, std::ios::binary);
  if (!fs::is_regular_file(file, ec) || !in) {
    error = "no se puede leer";
    return Read::kFailed;
  }
  if (fs::file_size(file, ec) > kMaxSize || ec) {
    error = "no es un fichero de ajustes (demasiado grande)";
    return Read::kFailed;
  }
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  for (size_t at = 0; at < text.size();) {
    const size_t end = std::min(text.find('\n', at), text.size());
    lines.push_back(text.substr(at, end - at));
    at = end + 1;
  }
  return Read::kOk;
}

struct Line {
  enum class Kind { kOther, kSection, kValue } kind = Kind::kOther;
  std::string_view name, value;
};

Line parse(std::string_view s) {
  if (s.starts_with("\xEF\xBB\xBF"))
    s.remove_prefix(3);
  s = trim(s);
  if (s.empty() || s[0] == ';' || s[0] == '#')
    return {};
  if (s[0] == '[')
    return s.back() == ']' ? Line{Line::Kind::kSection, trim(s.substr(1, s.size() - 2)), {}} : Line{};
  const size_t eq = s.find('=');
  return eq == std::string_view::npos ? Line{} : Line{Line::Kind::kValue, trim(s.substr(0, eq)), trim(s.substr(eq + 1))};
}

bool parse_yes_no(std::string_view text, bool& out) {
  if (text != "si" && text != "no")
    return false;
  out = text == "si";
  return true;
}

bool parse_percent(std::string_view text, std::optional<uint8_t>& out) {
  unsigned n = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), n);
  if (error != std::errc{} || end != text.data() + text.size() || n > unsigned(GameOptions::kMaxVolume))
    return false;
  out = uint8_t(n);
  return true;
}

}  // namespace

bool parse_scale(std::string_view text, uint32_t& out) {
  if (text == "auto")
    out = 0;
  else if (text.size() == 1 && text[0] >= '1' && text[0] <= '4')
    out = uint32_t(text[0] - '0');
  else
    return false;
  return true;
}

bool parse_graphics(std::string_view text, Settings::Graphics& out) {
  using G = Settings::Graphics;
  if (text != "auto" && text != "d3d12" && text != "vulkan")
    return false;
  out = text == "d3d12" ? G::kD3d12 : text == "vulkan" ? G::kVulkan : G::kAuto;
  return true;
}

Settings load_settings(const fs::path& file, std::vector<std::string>& notices) {
  Settings s;
  std::vector<std::string> lines;
  std::string error;
  if (read_lines(file, lines, error) == Read::kFailed)
    notices.push_back("fichero de ajustes: " + error);
  std::string section;
  for (const std::string& text : lines) {
    const Line line = parse(text);
    if (line.kind == Line::Kind::kSection)
      section = line.name;
    if (line.kind != Line::Kind::kValue || line.value.empty())
      continue;
    const std::string name = section + "/" + std::string(line.name);
    bool ok = true, yes = false;
    if (name == "Textos/ampliacion") {
      ok = parse_scale(line.value, s.text_upscale);
    } else if (name == "Pantalla/resolucion") {
      ok = parse_scale(line.value, s.resolution);
    } else if (name == "Pantalla/completa") {
      if (line.value == "auto")
        s.fullscreen = Settings::Fullscreen::kAuto;
      else if ((ok = parse_yes_no(line.value, yes)))
        s.fullscreen = yes ? Settings::Fullscreen::kYes : Settings::Fullscreen::kNo;
    } else if (name == "Pantalla/graficos") {
      ok = parse_graphics(line.value, s.graphics);
    } else if (name == "Avisos/windows") {
      s.notice_seen = line.value;
    } else if (name == "Pantalla/rendimiento") {
      ok = parse_yes_no(line.value, s.osd);
    } else if (name == "Pantalla/fps") {
      ok = parse_yes_no(line.value, s.fps);
    } else if (name == "Pantalla/sincronia") {
      ok = parse_yes_no(line.value, s.vsync);
    } else if (name == "Pantalla/esperar_efectos") {
      ok = parse_yes_no(line.value, s.wait_effects);
    } else if (name == "Texturas/hd") {
      ok = parse_yes_no(line.value, s.hd_textures);
    } else if (name == "Texturas/modelo") {
      if ((ok = line.value == "mezcla" || line.value == "pbrify"))
        s.hd_pbrify = line.value == "pbrify";
    } else if (name == "Texturas/escala") {
      uint32_t n = 0;
      if ((ok = parse_scale(line.value, n) && n != 1 && n != 3))
        s.hd_scale = n;
    } else if (name == "Sonido/salida") {
      if ((ok = line.value == "estereo" || line.value == "mono"))
        s.game.mono = line.value == "mono";
    } else if (name == "Sonido/musica") {
      ok = parse_percent(line.value, s.game.volume[0]);
    } else if (name == "Sonido/efectos") {
      ok = parse_percent(line.value, s.game.volume[1]);
    } else if (name == "Sonido/voces") {
      ok = parse_percent(line.value, s.game.volume[2]);
    } else if (name.starts_with("Controles/vibracion") && name.size() == 20 && name[19] >= '1' && name[19] <= '4') {
      if ((ok = parse_yes_no(line.value, yes)))
        s.game.rumble[size_t(name[19] - '1')] = yes;
    }
    if (!ok)
      notices.push_back(name + ": valor no válido, se ignora: " + std::string(line.value.substr(0, 40)));
  }
  return s;
}

bool save_setting(const fs::path& file, std::string_view section, std::string_view key, std::string_view value,
                  std::string& error) {
  std::vector<std::string> lines;
  if (read_lines(file, lines, error) == Read::kFailed)
    return false;  // no se pisa lo que no se ha podido leer
  const std::string eol = !lines.empty() && lines[0].ends_with('\r') ? "\r" : "";
  const std::string entry = std::string(key) + "=" + std::string(value) + eol;
  std::string current;
  size_t insert = lines.size();
  bool in_section = false, seen = false, done = false;
  for (size_t i = 0; i < lines.size(); ++i) {
    const Line line = parse(lines[i]);
    if (line.kind == Line::Kind::kSection) {
      in_section = line.name == section;
      if (in_section)
        seen = true, insert = i + 1;
    } else if (in_section && line.kind == Line::Kind::kValue) {
      insert = i + 1;
      if (line.name == key)  // todas las repetidas: al leer manda la última
        lines[i] = entry, done = true;
    }
  }
  if (!done) {
    if (!seen) {
      if (!lines.empty() && !eol.empty() && !lines.back().ends_with('\r'))
        lines.back() += eol;
      lines.push_back("[" + std::string(section) + "]" + eol);
      insert = lines.size();
    }
    if (insert > 0 && !eol.empty() && !lines[insert - 1].ends_with('\r'))
      lines[insert - 1] += eol;
    lines.insert(lines.begin() + ptrdiff_t(insert), entry);
  }

  std::error_code ec;
  if (file.has_parent_path())
    fs::create_directories(file.parent_path(), ec);
  fs::path temp = file;
  temp += ".tmp";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    for (const std::string& line : lines)
      out << line << '\n';
    out.close();
    if (!out) {
      error = "no se puede escribir";
      fs::remove(temp, ec);
      return false;
    }
  }
  fs::rename(temp, file, ec);
  if (ec) {
    error = "no se puede sustituir: " + ec.message();
    std::error_code ignored;
    fs::remove(temp, ignored);
    return false;
  }
  return true;
}

}  // namespace gatcha
