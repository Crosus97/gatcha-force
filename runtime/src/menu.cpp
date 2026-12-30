#include "menu.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstring>

namespace gatcha {
namespace {
enum Item { kText, kResolution, kTextures, kModel, kMake, kFullscreen, kPerformance, kContinue, kQuit, kItems };
constexpr float kFontPixels = 48;

std::string scale_value(uint32_t n) { return n == 0 ? "auto" : std::to_string(n); }
}  // namespace

void Menu::detect_language() {
  int count = 0;
  SDL_Locale** locales = SDL_GetPreferredLocales(&count);
  spanish_ = locales && count > 0 && locales[0]->language && std::strcmp(locales[0]->language, "es") == 0;
  SDL_free(locales);
}

void Menu::load_font() {
  ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
  atlas.AddFontDefault();  // la primera es la de los datos de rendimiento y el aviso de los gráficos
  const char* base = SDL_GetBasePath();
  const std::string path = std::string(base ? base : "") + "DroidSans.ttf";
  size_t size = 0;
  static void* data = nullptr;  // ImGui la lee mientras exista el atlas
  data = SDL_LoadFile(path.c_str(), &size);
  if (!data) {
    std::fprintf(stderr, "gatcha-runtime: falta %s: el menú usa la letra de ImGui\n", path.c_str());
    return;
  }
  ImFontConfig config;
  config.FontDataOwnedByAtlas = false;
  font_ = atlas.AddFontFromMemoryTTF(data, int(size), kFontPixels, &config);
}

std::vector<int> Menu::items() const {
  if (!textures.shown)
    return {kText, kResolution, kFullscreen, kPerformance, kContinue, kQuit};
  if (!textures.can_make)
    return {kText, kResolution, kTextures, kFullscreen, kPerformance, kContinue, kQuit};
  return {kText, kResolution, kTextures, kModel, kMake, kFullscreen, kPerformance, kContinue, kQuit};
}

void Menu::act(const MenuInput::Actions& a, Values& v) {
  if (open && textures.running) {  // el juego sigue parado hasta que acabe
    if ((a.accept || a.back) && cancel_textures)
      cancel_textures();
    return;
  }
  if (quitting_)
    return;
  if (a.toggle) {
    open = !open;
    row_ = 0;
    confirm_quit_ = false;
    return;
  }
  if (!open)
    return;
  const std::vector<int> rows = items();
  const int count = int(rows.size());
  row_ = std::min(row_, count - 1);
  if (a.back || (a.accept && rows[size_t(row_)] == kContinue)) {
    open = false;
    return;
  }
  if (a.dy != 0) {
    row_ = (row_ + a.dy + count) % count;
    confirm_quit_ = false;
  }
  const int item = rows[size_t(row_)];
  if (item == kQuit) {  // dos veces A: lo que no se haya guardado se pierde
    if (a.accept && confirm_quit_ && quit) {
      quitting_ = true;
      quit();
    }
    confirm_quit_ = confirm_quit_ || a.accept;
    return;
  }
  if (item == kMake) {
    if (a.accept && !(textures.ready && textures.same) && make_textures)
      make_textures();
    return;
  }
  const int step = a.dx != 0 ? a.dx : a.accept ? 1 : 0;
  if (step == 0)
    return;
  const auto cycle = [step](uint32_t n) { return uint32_t((int(n) + step + 5) % 5); };  // automático y 1 a 4
  const char *section = "Pantalla", *key = "";
  std::string value;
  switch (item) {
  case kText:
    v.text_upscale = cycle(v.text_upscale);
    section = "Textos", key = "ampliacion", value = scale_value(v.text_upscale);
    break;
  case kResolution:
    v.resolution = cycle(v.resolution);
    key = "resolucion", value = scale_value(v.resolution);
    break;
  case kTextures:
    v.hd = !v.hd;
    section = "Texturas", key = "hd", value = v.hd ? "si" : "no";
    break;
  case kModel:
    v.hd_pbrify = !v.hd_pbrify;
    section = "Texturas", key = "modelo", value = v.hd_pbrify ? "pbrify" : "mezcla";
    break;
  case kFullscreen:
    v.fullscreen = !v.fullscreen;
    key = "completa", value = v.fullscreen ? "si" : "no";
    break;
  case kPerformance:
    v.osd = !v.osd;
    key = "rendimiento", value = v.osd ? "si" : "no";
    break;
  default:
    return;
  }
  if (changed)
    changed(v, section, key, value);
}

std::string Menu::value_text(int item, const Values& v, uint32_t auto_text) const {
  const auto yes_no = [this](bool b) { return b ? tr("S\xC3\xAD", "On") : tr("No", "Off"); };
  switch (item) {
  case kText:
    if (v.text_upscale == 0)
      return std::string(tr("Autom\xC3\xA1tico", "Automatic")) + " (x" + std::to_string(auto_text) + ")";
    return v.text_upscale == 1 ? tr("No", "Off") : "x" + std::to_string(v.text_upscale);
  case kResolution:
    if (v.resolution == 0)
      return tr("La de la pantalla", "Same as the screen");
    return std::to_string(v.resolution * 640) + "x" + std::to_string(v.resolution * 480);
  case kTextures: return v.hd && !textures.ready ? tr("S\xC3\xAD, sin generar", "On, not made yet") : yes_no(v.hd);
  case kModel: return v.hd_pbrify ? tr("Solo PBRify", "PBRify only") : tr("Mezcla", "Mix");
  case kMake:
    if (textures.running)
      return textures.total ? std::to_string(100 * textures.done / textures.total) + " %" : tr("Preparando", "Starting");
    if (textures.ready && textures.same)
      return std::string(tr("Hechas", "Done")) + " (x" + std::to_string(textures.scale) + ")";
    return textures.started ? tr("Seguir", "Resume") : textures.ready ? tr("Otra vez", "Again") : tr("Empezar", "Start");
  case kFullscreen: return yes_no(v.fullscreen);
  case kPerformance: return yes_no(v.osd);
  case kQuit: return quitting_ ? tr("Saliendo", "Quitting") : confirm_quit_ ? tr("\xC2\xBFSeguro?", "Are you sure?") : "";
  default: return "";
  }
}

void Menu::draw(const Values& values, uint32_t auto_text) const {
  if (!open)
    return;
  const char* const names[kItems] = {
      tr("Texto n\xC3\xADtido", "Sharp text"), tr("Resoluci\xC3\xB3n", "Resolution"),
      tr("Texturas HD", "HD textures"), tr("Modelo de las texturas", "Texture model"),
      tr("Generar texturas HD", "Make HD textures"),
      tr("Pantalla completa", "Fullscreen"), tr("Datos de rendimiento", "Performance overlay"),
      tr("Seguir jugando", "Continue"), tr("Salir del juego", "Quit game")};
  const char* const help[kItems] = {
      tr("Redibuja los bordes de los textos, los men\xC3\xBAs y los marcadores del juego.",
         "Redraws the edges of the game's text, menus and HUD."),
      tr("A la que dibuja el juego. M\xC3\xA1s alta, bordes m\xC3\xA1s suaves y m\xC3\xA1s trabajo.",
         "What the game draws at. Higher is smoother and heavier."),
      tr("Escenarios, robots y dibujos m\xC3\xA1s definidos.", "Sharper stages, robots and pictures."),
      tr("Mezcla: Real-CUGAN en los dibujos y PBRify en cielos y suelos.",
         "Mix: Real-CUGAN for drawings, PBRify for skies and floors."),
      "", "", tr("Tambi\xC3\xA9n con F1 o Select + R1.", "Also with F1 or Select + R1."), "",
      confirm_quit_ ? tr("Pulsa A otra vez para salir.", "Press A again to quit.")
                    : tr("Cierra Gatcha Force. Lo que no hayas guardado se pierde.", "Closes Gatcha Force. Anything you have not saved is lost.")};
  const std::string size = textures.scale == 4 ? "800 MB" : "200 MB";
  std::string make = std::string(tr("Una sola vez, a partir de tu disco. Unos minutos y ", "Only once, from your own disc. A few minutes and ")) + size + ".";
  std::string make2 = textures.battery ? tr("Est\xC3\xA1s con bater\xC3\xAD" "a: mejor, enchufado.", "You are on battery: better plugged in.") : "";
  if (make2.empty() && textures.ready && !textures.same)
    make2 = tr("Sustituyen a las que hay ahora.", "They replace the current ones.");
  using Problem = Textures::Problem;
  if (textures.running) {
    make = std::to_string(textures.done) + " / " + std::to_string(textures.total);
    make2 = tr("El juego espera. Si cancelas, luego sigue donde se qued\xC3\xB3.", "The game waits. If you cancel, it resumes later where it stopped.");
  } else if (textures.problem == Problem::NoSpace) {
    make = std::string(tr("Falta espacio en el disco: ", "Not enough disk space: ")) + std::to_string(textures.missing_mb) + tr(" MB m\xC3\xA1s.", " MB more.");
  } else if (textures.problem == Problem::NoGpu) {
    make = tr("Hace falta una tarjeta gr\xC3\xA1" "fica con Vulkan.", "A graphics card with Vulkan is needed.");
  } else if (textures.problem == Problem::Failed) {
    make = tr("No se han podido terminar. Prueba otra vez: sigue donde se qued\xC3\xB3.", "They could not be finished. Try again: it resumes where it stopped.");
  }
  const char* const later = tr("Se ve al seguir jugando.", "You will see it when you continue.");

  ImDrawList& list = *ImGui::GetForegroundDrawList();
  const ImVec2 screen = ImGui::GetIO().DisplaySize;
  const float s = std::min(screen.y / 720.0f, screen.x / 900.0f);
  ImFont* font = font_ ? font_ : ImGui::GetFont();
  const auto text = [&](float x, float y, float size, ImU32 color, const std::string& t, float align) {
    const float width = font->CalcTextSizeA(size * s, FLT_MAX, 0, t.c_str()).x;
    list.AddText(font, size * s, {x - width * align, y}, color, t.c_str());
    return width;
  };
  constexpr ImU32 kWhite = IM_COL32(255, 255, 255, 255), kSoft = IM_COL32(190, 200, 215, 255),
                  kAccent = IM_COL32(255, 205, 60, 255);
  const std::vector<int> rows = items();
  const int count = int(rows.size()), current = textures.running ? int(std::find(rows.begin(), rows.end(), kMake) - rows.begin()) : std::min(row_, count - 1);
  const float width = 820 * s, row = (count > 5 ? 50 : 58) * s, pad = 32 * s, height = float(count) * row + 230 * s;
  const float x = (screen.x - width) / 2, y = (screen.y - height) / 2;
  list.AddRectFilled({0, 0}, screen, IM_COL32(0, 0, 0, 130));
  list.AddRectFilled({x, y}, {x + width, y + height}, IM_COL32(18, 24, 38, 240), 14 * s);
  text(x + pad, y + 24 * s, 38, kWhite, tr("Ajustes", "Settings"), 0);
  for (int i = 0; i < count; ++i) {
    const int item = rows[size_t(i)];
    const float top = y + 88 * s + float(i) * row, base = top + (row - 28 * s) / 2, mid = top + row / 2;
    const bool selected = i == current;
    if (selected)
      list.AddRectFilled({x + pad / 2, top + 3 * s}, {x + width - pad / 2, top + row - 3 * s},
                         IM_COL32(60, 84, 130, 255), 8 * s);
    text(x + pad, base, 28, selected ? kWhite : kSoft, names[item], 0);
    if (item == kContinue)
      continue;
    const float right = x + width - pad - 22 * s;
    const float w = text(right, base, 28, selected ? kAccent : kSoft, value_text(item, values, auto_text), 1);
    if (item == kMake && textures.running && textures.total) {
      const float bar = x + pad, end = x + width - pad, at = bar + (end - bar) * float(textures.done) / float(textures.total);
      list.AddRectFilled({bar, top + row - 8 * s}, {end, top + row - 4 * s}, IM_COL32(18, 24, 38, 255));
      list.AddRectFilled({bar, top + row - 8 * s}, {at, top + row - 4 * s}, kAccent);
    }
    if (selected && item != kMake && item != kQuit) {
      const float r = 8 * s, a = right + 14 * s, b = right - w - 14 * s;
      list.AddTriangleFilled({a, mid - r}, {a + r, mid}, {a, mid + r}, kAccent);
      list.AddTriangleFilled({b, mid - r}, {b, mid + r}, {b - r, mid}, kAccent);
    }
  }
  const float foot = y + 88 * s + float(count) * row + 14 * s;
  const int item = rows[size_t(current)];
  if (item == kMake) {
    text(x + pad, foot, 21, kSoft, make, 0);
    text(x + pad, foot + 28 * s, 21, kSoft, make2, 0);
  } else if (item == kTextures && values.hd && !textures.ready) {
    text(x + pad, foot, 21, kSoft, tr("A\xC3\xBAn no est\xC3\xA1n hechas: elige \xC2\xABGenerar texturas HD\xC2\xBB.", "Not made yet: choose \"Make HD textures\"."), 0);
  } else {
    text(x + pad, foot, 21, kSoft, help[item], 0);
    if (item == kModel)
      text(x + pad, foot + 28 * s, 21, kSoft, tr("Si lo cambias, hay que generarlas otra vez.", "If you change it, they have to be made again."), 0);
    if (item == kText || item == kResolution || item == kTextures)
      text(x + pad, foot + 28 * s, 21, kSoft, later, 0);
  }
  text(x + pad, foot + 74 * s, 21, kSoft,
       textures.running ? tr("A o B: cancelar", "A or B: cancel") : tr("Cruceta o palanca: elegir y cambiar     A: aceptar     B: volver al juego",
          "D-pad or stick: choose and change     A: accept     B: back to the game"), 0);
}

}  // namespace gatcha
