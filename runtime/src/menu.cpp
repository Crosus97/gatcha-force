#include "menu.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstring>

namespace gatcha {
namespace {
enum Item { kText, kResolution, kFullscreen, kPerformance, kContinue };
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

void Menu::act(const MenuInput::Actions& a, Values& v) {
  if (a.toggle) {
    open = !open;
    item_ = 0;
    return;
  }
  if (!open)
    return;
  if (a.back || (a.accept && item_ == kContinue)) {
    open = false;
    return;
  }
  if (a.dy != 0)
    item_ = (item_ + a.dy + kItems) % kItems;
  const int step = a.dx != 0 ? a.dx : a.accept ? 1 : 0;
  if (step == 0)
    return;
  const auto cycle = [step](uint32_t n) { return uint32_t((int(n) + step + 5) % 5); };  // automático y 1 a 4
  const char *section = "Pantalla", *key = "";
  std::string value;
  switch (item_) {
  case kText:
    v.text_upscale = cycle(v.text_upscale);
    section = "Textos", key = "ampliacion", value = scale_value(v.text_upscale);
    break;
  case kResolution:
    v.resolution = cycle(v.resolution);
    key = "resolucion", value = scale_value(v.resolution);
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
  case kFullscreen: return yes_no(v.fullscreen);
  case kPerformance: return yes_no(v.osd);
  default: return "";
  }
}

void Menu::draw(const Values& values, uint32_t auto_text) const {
  if (!open)
    return;
  const char* const names[kItems] = {
      tr("Texto n\xC3\xADtido", "Sharp text"), tr("Resoluci\xC3\xB3n", "Resolution"),
      tr("Pantalla completa", "Fullscreen"), tr("Datos de rendimiento", "Performance overlay"),
      tr("Seguir jugando", "Continue")};
  const char* const help[kItems] = {
      tr("Redibuja los bordes de los textos, los men\xC3\xBAs y los marcadores del juego.",
         "Redraws the edges of the game's text, menus and HUD."),
      tr("A la que dibuja el juego. M\xC3\xA1s alta, bordes m\xC3\xA1s suaves y m\xC3\xA1s trabajo.",
         "What the game draws at. Higher is smoother and heavier."),
      "", tr("Tambi\xC3\xA9n con F1 o Select + R1.", "Also with F1 or Select + R1."), ""};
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
  const float width = 760 * s, row = 58 * s, pad = 32 * s, height = 5 * row + 230 * s;
  const float x = (screen.x - width) / 2, y = (screen.y - height) / 2;
  list.AddRectFilled({0, 0}, screen, IM_COL32(0, 0, 0, 130));
  list.AddRectFilled({x, y}, {x + width, y + height}, IM_COL32(18, 24, 38, 240), 14 * s);
  text(x + pad, y + 24 * s, 38, kWhite, tr("Ajustes", "Settings"), 0);
  for (int i = 0; i < kItems; ++i) {
    const float top = y + 88 * s + float(i) * row, base = top + (row - 28 * s) / 2, mid = top + row / 2;
    const bool selected = i == item_;
    if (selected)
      list.AddRectFilled({x + pad / 2, top + 3 * s}, {x + width - pad / 2, top + row - 3 * s},
                         IM_COL32(60, 84, 130, 255), 8 * s);
    text(x + pad, base, 28, selected ? kWhite : kSoft, names[i], 0);
    if (i == kContinue)
      continue;
    const float right = x + width - pad - 22 * s;
    const float w = text(right, base, 28, selected ? kAccent : kSoft, value_text(i, values, auto_text), 1);
    if (selected) {
      const float r = 8 * s, a = right + 14 * s, b = right - w - 14 * s;
      list.AddTriangleFilled({a, mid - r}, {a + r, mid}, {a, mid + r}, kAccent);
      list.AddTriangleFilled({b, mid - r}, {b, mid + r}, {b - r, mid}, kAccent);
    }
  }
  const float foot = y + 88 * s + kItems * row + 14 * s;
  text(x + pad, foot, 21, kSoft, help[item_], 0);
  if (item_ == kText || item_ == kResolution)
    text(x + pad, foot + 28 * s, 21, kSoft, later, 0);
  text(x + pad, foot + 74 * s, 21, kSoft,
       tr("Cruceta o palanca: elegir y cambiar     A: aceptar     B: volver al juego",
          "D-pad or stick: choose and change     A: accept     B: back to the game"), 0);
}

}  // namespace gatcha
