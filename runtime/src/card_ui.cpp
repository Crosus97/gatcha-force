#include "card_ui.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <vector>

namespace gatcha {
namespace {

constexpr auto kIconTime = std::chrono::milliseconds(1000);  // lo menos que se ve el icono
constexpr float kFontPixels = 48;

struct Text {
  std::string title;
  std::vector<std::string> body;
};

// Qué ha pasado, con palabras nuestras: el número es el del mensaje del juego (docs/MENU-AJUSTES.md).
Text describe(int message, uint32_t slot, const std::string& folder) {
  const Text cannot_write{"Can't write to the saves folder", {folder, "Check the free space and the folder's permissions."}};
  switch (message) {
  case 6: return {"Couldn't load your save", {"The file could not be read."}};
  case 8:
    if (!folder.empty())
      return {"Couldn't save", {"Can't write to the saves folder:", folder, "Check the free space and the folder's permissions."}};
    return {"Couldn't save", {"Something went wrong while writing your save."}};
  case 9:
  case 13:
    if (!folder.empty()) {
      Text t = cannot_write;
      if (message == 13)
        t.body.push_back("You can still play, but nothing will be saved.");
      return t;
    }
    if (slot == 1)
      return {"Slot B is empty", {"Gatcha Force only has a memory card in Slot A."}};
    return {"No memory card", {"The game was started without one: nothing will be saved."}};
  case 10: return {"No save yet", {"There is no Gotcha Force save on the memory card."}};
  case 11: return {"This is not a memory card", {}};
  case 12: return {"No room for the save", {"There are too many saves in the folder.", "Move some of them somewhere else and try again."}};
  case 19: return {"Couldn't delete the save", {}};
  case 20:
    return {"Your save is damaged",
            {"The game can't use it, and can't save until it is deleted.", "The damaged file is kept in the \"borradas\" folder."}};
  case 21:
  case 22: return {"The memory card is damaged", {"It has to be formatted, and everything on it will be lost."}};
  case 23:
  case 24: return {"The memory card can't be used", {}};
  case 25: return {"This is a different save", {"It has changed since you loaded it, so the game won't save over it."}};
  case 26: return {"This is not the same memory card", {"Put the original save back, or continue without saving."}};
  default: return {"Memory card problem", {"Message " + std::to_string(message) + "."}};
  }
}

const char* option_text(uint8_t n) {
  switch (n) {
  case 27: return "Yes";
  case 28: return "No";
  case 29: return "Start without saving";
  case 30:  // cambiar de tarjeta
  case 41:  // poner una tarjeta
  case 42: return "Try again";
  case 32: return "Format";
  case 33: return "Delete";
  case 34: return "Quit without saving";
  case 35: return "Continue without saving";
  case 36: return "Start without loading";
  case 37: return "Continue without loading";
  case 38: return "Quit the trade";
  case 39: return "Return to menu";
  case 40: return "Start game";
  default: return "?";
  }
}

}  // namespace

void CardUi::busy(bool on) {
  std::lock_guard lock(mutex_);
  if (on == busy_)
    return;
  const auto now = Clock::now();
  busy_ = on;
  if (on) {
    if (now >= busy_until_)
      busy_since_ = now;
  } else {
    busy_until_ = std::max(now, busy_since_ + kIconTime);
  }
}

void CardUi::open(int message, uint32_t slot, const std::string& folder) {
  std::lock_guard lock(mutex_);
  window_ = {message, slot, folder, {}};
}

void CardUi::options(const Options& options) {
  std::lock_guard lock(mutex_);
  window_.options = options;
}

void CardUi::close() {
  std::lock_guard lock(mutex_);
  window_.message = -1;
}

void CardUi::load_font() {
  const char* base = SDL_GetBasePath();
  const std::string path = std::string(base ? base : "") + "LilitaOne-Regular.ttf";
  size_t size = 0;
  static void* data = nullptr;  // ImGui la lee mientras exista el atlas
  data = SDL_LoadFile(path.c_str(), &size);
  if (!data) {
    std::fprintf(stderr, "gatcha-runtime: falta %s: las ventanas usan la letra de ImGui\n", path.c_str());
    return;
  }
  ImFontConfig config;
  config.FontDataOwnedByAtlas = false;
  font_ = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(data, int(size), kFontPixels, &config);
}

void CardUi::draw() {
  Window window;
  const auto now = Clock::now();
  bool icon;
  float phase;
  {
    std::lock_guard lock(mutex_);
    window = window_;
    icon = busy_ || now < busy_until_;
    phase = std::chrono::duration<float>(now - busy_since_).count();
  }
  if (!icon && window.message < 0)
    return;
  ImDrawList& list = *ImGui::GetForegroundDrawList();
  const ImVec2 screen = ImGui::GetIO().DisplaySize;
  const float s = std::min(screen.y / 800.0f, screen.x / 1067.0f);

  if (window.message < 0) {
    // Una tarjeta que late, en la esquina de la imagen (4:3) y por encima del aviso «Preparando gráficos».
    const float w = 32 * s, h = 41 * s, cut = 9 * s;
    const float x = (screen.x + std::min(screen.x, screen.y * 4 / 3)) / 2 - 28 * s - w, y = screen.y - 62 * s - h;
    const float glow = 0.72f + 0.28f * std::cos(phase * 6.2831853f);
    const auto color = [glow](int r, int g, int b) { return IM_COL32(r, g, b, int(255 * glow)); };
    const ImVec2 shape[] = {{x, y}, {x + w - cut, y}, {x + w, y + cut}, {x + w, y + h}, {x, y + h}};
    list.AddConvexPolyFilled(shape, 5, color(76, 74, 156));
    list.AddPolyline(shape, 5, color(10, 12, 24), ImDrawFlags_Closed, 6 * s);
    list.AddPolyline(shape, 5, color(207, 210, 255), ImDrawFlags_Closed, 2.5f * s);
    list.AddRectFilled({x + 7 * s, y + 9 * s}, {x + w - 7 * s, y + 23 * s}, color(207, 210, 255), 1.5f * s);
    return;
  }

  ImFont* font = font_ ? font_ : ImGui::GetFont();
  const Text text = describe(window.message, window.slot, window.folder);
  constexpr float kTitle = 40, kBody = 25, kOption = 30, kHint = 21, kOptionRow = 46, kPad = 34;
  const auto width_of = [&](const std::string& t, float size) { return font->CalcTextSizeA(size * s, FLT_MAX, 0, t.c_str()).x; };
  // Lo que no quepa a lo ancho (una carpeta larga) se encoge.
  const float widest = screen.x - 80 * s;
  float inner = std::max(560 * s, width_of(text.title, kTitle));
  for (const std::string& line : text.body)
    inner = std::max(inner, width_of(line, kBody));
  const float width = std::min(inner + 2 * kPad * s, widest);
  inner = width - 2 * kPad * s;
  const auto& options = window.options;
  const bool waits = options.count == 0;  // sin opciones: el juego sigue solo o con un botón
  const float height =
      (kPad * 2 + kTitle + 16 + float(text.body.size()) * 34 + (waits ? 0 : 18 + float(options.count) * kOptionRow + 14 + kHint)) * s;
  const float x = (screen.x - width) / 2, y = (screen.y - height) / 2;
  const auto centered = [&](const std::string& t, float top, float size, ImU32 color) {
    const float w = width_of(t, size), fit = std::min(1.0f, inner / std::max(w, 1.0f));
    const ImVec2 at{x + (width - w * fit) / 2, top + size * s * (1 - fit) / 2};
    list.AddText(font, size * s * fit, {at.x + 2 * s, at.y + 2 * s}, IM_COL32(0, 0, 0, 200), t.c_str());
    list.AddText(font, size * s * fit, at, color, t.c_str());
  };
  list.AddRectFilled({0, 0}, screen, IM_COL32(0, 0, 0, 140));
  list.AddRectFilled({x, y}, {x + width, y + height}, IM_COL32(20, 26, 42, 250), 18 * s);
  list.AddRect({x, y}, {x + width, y + height}, IM_COL32(232, 205, 24, 255), 18 * s, 0, 4 * s);
  float top = y + kPad * s;
  centered(text.title, top, kTitle, IM_COL32(232, 205, 24, 255));
  top += (kTitle + 16) * s;
  for (const std::string& line : text.body) {
    centered(line, top, kBody, IM_COL32(255, 255, 255, 255));
    top += 34 * s;
  }
  if (waits)
    return;
  top += 18 * s;
  for (int i = 0; i < options.count; ++i) {
    const bool selected = i == options.cursor;
    if (selected)
      list.AddRectFilled({x + kPad * s, top}, {x + width - kPad * s, top + (kOptionRow - 4) * s},
                         options.chosen ? IM_COL32(37, 201, 232, 255) : IM_COL32(40, 63, 112, 255), 21 * s);
    centered(option_text(options.text[size_t(i)]), top + (kOptionRow - 4 - kOption) / 2 * s, kOption,
             selected ? IM_COL32(77, 255, 95, 255) : IM_COL32(37, 208, 59, 255));
    top += kOptionRow * s;
  }
  centered("D-pad: choose     A: accept", top + 14 * s, kHint, IM_COL32(170, 182, 205, 255));
}

}  // namespace gatcha
