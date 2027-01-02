#include "menu.hpp"

#include "session_log.hpp"

#include "gatcha_version.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace gatcha {
namespace {
enum Channel { kPicture, kSound, kControls, kExtras, kChannels };
constexpr const char* kChannelNames[kChannels] = {"Picture", "Sound", "Controls", "Extras"};
enum Item {
  kScreen, kResolution, kGraphics, kVsync, kCounter, kNewEffects, kTextures, kModel, kMake, kText,
  kWidescreen, kModernFont, kSmoothEdges, kHighFps, kResetPicture,
  kOutput, kMusic, kEffects, kVoices, kResetSound,
  kRumble1, kRumble2, kRumble3, kRumble4, kMapping, kIcons, kGyro, kResetControls,
  kCredits, kLanguage, kAchievements, kSkipIntro, kNotice, kResetAll, kQuit, kVersion, kItems
};
constexpr const char* kNames[] = {
    "Screen", "Internal resolution", "Graphics API", "V-sync", "FPS counter", "New effects", "HD textures", "Texture model", "Make HD textures",
    "Text sharpness", "Widescreen", "Modern font", "Smooth edges", "More than 60 FPS", "Reset this tab",
    "Output", "Music", "Effects", "Voices", "Reset this tab",
    "Vibration, player 1", "Vibration, player 2", "Vibration, player 3", "Vibration, player 4",
    "Button mapping", "Button icons", "Gyro aiming", "Reset this tab",
    "Game credits", "Language", "Achievements", "Skip intro", "Windows notice", "Reset everything", "Quit Gatcha Force", "Version"};
static_assert(std::size(kNames) == kItems);
// Las acciones de PadAction, con su botón del juego. De dónde sale cada una: docs/ANALISIS.md, «Controles del juego».
constexpr const char* kActionNames[kPadActions] = {"Jump, accept (A)", "Attack, back (B)", "Special attack (X)", "Power up (Y)",
                                                   "Change target (R)", "Aim at an ally (Z)", "L button", "Pause (Start)"};
constexpr auto kListenTime = std::chrono::seconds(6);
constexpr float kFontPixels = 48;
constexpr int kVolumeStep = 5;

constexpr auto kTubeStep = std::chrono::milliseconds(32), kSnowTime = std::chrono::milliseconds(200);
constexpr struct { float w, h; } kTube[] = {{6, 6}, {14, 10}, {60, 5}, {260, 4}, {560, 4}, {771, 6}, {771, 60}, {771, 260}, {771, 636}};
constexpr float kFlash[] = {.5f, .1f, .3f, .05f};  // al encender, ya con la imagen
constexpr int kTubeSteps = int(std::size(kTube)), kFlashSteps = int(std::size(kFlash));

const char* graphics_value(Settings::Graphics g) {
  return g == Settings::Graphics::kD3d12 ? "d3d12" : g == Settings::Graphics::kVulkan ? "vulkan" : "auto";
}
std::string scale_value(uint32_t n) { return n == 0 ? "auto" : std::to_string(n); }
bool is_volume(int item) { return item >= kMusic && item <= kVoices; }
bool is_rumble(int item) { return item >= kRumble1 && item <= kRumble4; }
// Lo que está en docs/ROADMAP.md y todavía no existe.
bool is_coming(int item) {
  return (item == kMapping && !kButtonMapping) || (item >= kWidescreen && item <= kHighFps) || (item >= kIcons && item <= kGyro) || (item >= kLanguage && item <= kSkipIntro);
}
}  // namespace

void Menu::load_font(ImFont* title) {
  title_ = title;
  const char* base = SDL_GetBasePath();
  const std::string path = std::string(base ? base : "") + "DroidSans.ttf";
  size_t size = 0;
  static void* data = nullptr;  // ImGui la lee mientras exista el atlas
  data = SDL_LoadFile(path.c_str(), &size);
  if (!data) {
    std::fprintf(stderr, "gatcha-runtime: falta %s: el menú usa la letra de ImGui\n", hide_user(path).c_str());
    return;
  }
  ImFontConfig config;
  config.FontDataOwnedByAtlas = false;
  font_ = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(data, int(size), kFontPixels, &config);
}

void Menu::show(bool in_tv) {
  in_tv_ = in_tv;
  state_ = State::Opening;
  since_ = Clock::now();
  snow_until_ = {};
  if (!from_credits_ || !in_tv)
    channel_ = row_ = 0;
  confirm_ = from_credits_ = to_credits_ = mapping_ = false;
  listening_.reset();
  message_.clear();
}

void Menu::hide() { state_ = State::Closed; }

void Menu::close() {
  state_ = State::Closing;
  since_ = Clock::now();
}

std::vector<int> Menu::items() const {
  switch (channel_) {
  case kPicture: {
    std::vector<int> rows{kScreen, kResolution, kVsync, kCounter, kNewEffects};
    if (!graphics_in_use.empty())
      rows.insert(rows.begin() + 2, kGraphics);
    if (textures.shown)
      rows.push_back(kTextures);
    if (textures.shown && textures.can_make)
      rows.insert(rows.end(), {kModel, kMake});
    rows.insert(rows.end(), {kText, kWidescreen, kModernFont, kSmoothEdges, kHighFps, kResetPicture});
    return rows;
  }
  case kSound: return {kOutput, kMusic, kEffects, kVoices, kResetSound};
  case kControls: return {kRumble1, kRumble2, kRumble3, kRumble4, kMapping, kIcons, kGyro, kResetControls};
  default: {
    std::vector<int> rows = in_tv_ ? std::vector<int>{kCredits, kLanguage, kAchievements, kSkipIntro, kResetAll, kQuit, kVersion}
                                   : std::vector<int>{kLanguage, kAchievements, kSkipIntro, kQuit, kVersion};
    if (show_notice)
      rows.insert(rows.end() - 2 - int(in_tv_), kNotice);
    return rows;
  }
  }
}

bool Menu::confirms(int item) const {
  return item == kResetPicture || item == kResetSound || item == kResetControls || item == kResetAll || item == kQuit;
}

bool Menu::locked(int item) const { return is_coming(item) || item == kVersion || (item == kScreen && always_fullscreen); }

void Menu::restore_picture(Values& v) {
  v = defaults;
  if (!changed)
    return;
  changed(v, "Pantalla", "rendimiento", "no");
  changed(v, "Pantalla", "completa", "auto");
  changed(v, "Pantalla", "resolucion", "auto");
  if (!graphics_in_use.empty())
    changed(v, "Pantalla", "graficos", "auto");
  changed(v, "Pantalla", "sincronia", "si");
  changed(v, "Pantalla", "fps", "no");
  changed(v, "Pantalla", "esperar_efectos", "si");
  changed(v, "Textos", "ampliacion", "auto");
  changed(v, "Texturas", "hd", "no");
  changed(v, "Texturas", "modelo", "mezcla");
}

void Menu::act(const MenuInput::Actions& a, Values& v) {
  const auto now = Clock::now();
  if (state_ == State::Opening && now - since_ >= kTubeStep * (kTubeSteps + kFlashSteps))
    state_ = State::Open;
  if (state_ == State::Closing && now - since_ >= kTubeStep * kTubeSteps) {
    state_ = State::Closed;
    if (in_tv_) {
      from_credits_ = to_credits_;
      if (const auto& next = to_credits_ ? credits : left)
        next();
    }
    return;
  }
  if (state_ == State::Closed) {
    if (a.toggle)
      show(false);
    return;
  }
  if (state_ != State::Open || quitting_)
    return;
  if (textures.running) {  // el juego sigue parado hasta que acabe
    if ((a.accept || a.back) && cancel_textures)
      cancel_textures();
    return;
  }
  if (listening_) {
    if (a.toggle || now >= listen_until_)
      heard("Nothing changed.");
    return;
  }
  if (mapping_ && !a.toggle) {
    act_buttons(a);
    return;
  }
  if (a.toggle || a.back) {
    play(OptionUi::Sound::Back);
    close();
    return;
  }
  if (a.channel != 0) {
    channel_ = (channel_ + a.channel + kChannels) % kChannels;
    row_ = 0;
    confirm_ = false;
    snow_until_ = now + kSnowTime;
    play(OptionUi::Sound::Move);
    return;
  }
  const std::vector<int> rows = items();
  const int count = int(rows.size());
  row_ = std::min(row_, count - 1);
  if (a.dy != 0) {
    row_ = (row_ + a.dy + count) % count;
    confirm_ = false;
    play(OptionUi::Sound::Move);
  }
  const int item = rows[size_t(row_)];
  if (locked(item))
    return;
  if (confirms(item)) {
    if (!a.accept)
      return;
    play(OptionUi::Sound::Accept);
    if (!confirm_) {
      confirm_ = true;
      return;
    }
    confirm_ = false;
    GameOptions g = game;
    if (item == kQuit) {  // lo que no se haya guardado se pierde
      if (quit) {
        quitting_ = true;
        quit();
      }
    } else if (item == kResetSound) {
      g.mono = {};
      g.volume = GameOptions{}.volume;
      if (game_changed)
        game_changed(g);
    } else if (item == kResetControls) {
      if (reset_buttons)
        for (int device : {0, 1})
          reset_buttons(device);
      g.rumble = 0;
      if (game_changed)
        game_changed(g);
    } else {
      restore_picture(v);
      if (item == kResetAll && game_reset)
        game_reset();
      if (item == kResetAll && reset_buttons)
        for (int device : {0, 1})
          reset_buttons(device);
    }
    return;
  }
  if (item == kMake) {
    if (a.accept && !(textures.ready && textures.same) && make_textures) {
      play(OptionUi::Sound::Accept);
      make_textures();
    }
    return;
  }
  if (item == kCredits) {
    if (a.accept) {
      play(OptionUi::Sound::Accept);
      to_credits_ = true;
      close();
    }
    return;
  }
  if (item == kNotice) {
    if (a.accept) {
      play(OptionUi::Sound::Accept);
      show_notice();
    }
    return;
  }
  if (item == kMapping) {
    if (a.accept) {
      play(OptionUi::Sound::Accept);
      mapping_ = true;
      device_ = buttons.controller ? 0 : 1;
      row_ = slot_ = 0;
      message_.clear();
    }
    return;
  }
  const int step = a.dx != 0 ? a.dx : a.accept ? 1 : 0;
  if (step == 0)
    return;
  if (is_volume(item)) {
    GameOptions g = game;
    uint8_t& volume = g.volume[size_t(item - kMusic)];
    constexpr int kLast = GameOptions::kMaxVolume;
    // Con la cruceta se para en los extremos; con A da la vuelta.
    volume = uint8_t(a.dx != 0 ? std::clamp(int(volume) + step * kVolumeStep, 0, kLast) : volume >= kLast ? 0 : std::min(volume + kVolumeStep, kLast));
    if (g == game)
      return;
    play(OptionUi::Sound::Move);
    if (game_changed)
      game_changed(g);
    return;
  }
  play(OptionUi::Sound::Move);
  if (item == kOutput || is_rumble(item)) {
    GameOptions g = game;
    if (item == kOutput)
      g.mono = !g.mono;
    else
      g.rumble ^= uint8_t(1u << (item - kRumble1));
    if (game_changed)
      game_changed(g);
    return;
  }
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
  case kGraphics:
    v.graphics = Settings::Graphics((int(v.graphics) + step + 3) % 3);
    key = "graficos", value = graphics_value(v.graphics);
    break;
  case kTextures:
    v.hd = !v.hd;
    section = "Texturas", key = "hd", value = v.hd ? "si" : "no";
    break;
  case kModel:
    v.hd_pbrify = !v.hd_pbrify;
    section = "Texturas", key = "modelo", value = v.hd_pbrify ? "pbrify" : "mezcla";
    break;
  case kScreen:
    v.fullscreen = !v.fullscreen;
    key = "completa", value = v.fullscreen ? "si" : "no";
    break;
  case kVsync:
    v.vsync = !v.vsync;
    key = "sincronia", value = v.vsync ? "si" : "no";
    break;
  case kNewEffects:
    v.wait_effects = !v.wait_effects;
    key = "esperar_efectos", value = v.wait_effects ? "si" : "no";
    break;
  case kCounter: {  // nada, el contador o todos los datos
    const int mode = ((v.osd ? 2 : v.fps ? 1 : 0) + step + 3) % 3;
    v.osd = mode == 2;
    if (v.fps != (mode == 1)) {
      v.fps = mode == 1;
      if (changed)
        changed(v, section, "fps", v.fps ? "si" : "no");
    }
    key = "rendimiento", value = v.osd ? "si" : "no";
    break;
  }
  default:
    return;
  }
  if (changed)
    changed(v, section, key, value);
}

// La página de los botones: ocho acciones con dos botones cada una, y restaurar.
void Menu::act_buttons(const MenuInput::Actions& a) {
  if (a.back) {
    play(OptionUi::Sound::Back);
    mapping_ = confirm_ = false;
    const std::vector<int> rows = items();
    row_ = int(std::find(rows.begin(), rows.end(), kMapping) - rows.begin());
    return;
  }
  if (a.channel != 0 || a.dx != 0 || a.dy != 0) {
    if (a.channel != 0)
      device_ ^= 1;
    else if (a.dy != 0)
      row_ = (row_ + a.dy + kPadActions + 1) % (kPadActions + 1);
    else if (row_ < kPadActions)
      slot_ ^= 1;
    confirm_ = false;
    message_.clear();
    play(OptionUi::Sound::Move);
  }
  if (row_ == kPadActions) {
    if (a.accept) {
      play(OptionUi::Sound::Accept);
      if (confirm_ && reset_buttons)
        reset_buttons(device_);
      message_ = confirm_ ? "Done." : "";
      confirm_ = !confirm_;
    }
    return;
  }
  if (device_ == 0 && !buttons.controller)
    return;
  if (a.accept) {
    play(OptionUi::Sound::Accept);
    listening_ = Slot{device_, row_, slot_};
    listen_until_ = Clock::now() + kListenTime;
  } else if (a.clear && clear_button) {
    play(OptionUi::Sound::Back);
    message_ = clear_button(device_, row_, slot_);
  }
}

void Menu::heard(std::string message) {
  listening_.reset();
  message_ = std::move(message);
  play(OptionUi::Sound::Accept);
}

std::string Menu::value_text(int item, const Values& v, uint32_t auto_text) const {
  const auto on_off = [](bool b) { return b ? "On" : "Off"; };
  if (is_rumble(item))
    return on_off(game.rumble >> (item - kRumble1) & 1);
  if (is_coming(item))
    return "Coming soon";
  if (confirms(item))
    return item == kQuit && quitting_ ? "Quitting" : confirm_ && items()[size_t(row_)] == item ? "Are you sure?" : "";
  switch (item) {
  case kScreen: return v.fullscreen || always_fullscreen ? "Fullscreen" : "Window";
  case kText:
    if (v.text_upscale == 0)
      return "Automatic (x" + std::to_string(auto_text) + ")";
    return v.text_upscale == 1 ? "Off" : "x" + std::to_string(v.text_upscale);
  case kResolution:
    if (v.resolution == 0)
      return "Same as screen";
    return std::to_string(v.resolution * 640) + "x" + std::to_string(v.resolution * 480);
  case kGraphics:
    return v.graphics == Settings::Graphics::kD3d12    ? "Direct3D 12"
           : v.graphics == Settings::Graphics::kVulkan ? "Vulkan"
                                                       : "Automatic";
  case kTextures: return v.hd && !textures.ready ? "On, not made yet" : on_off(v.hd);
  case kModel: return v.hd_pbrify ? "PBRify only" : "Mix";
  case kMake:
    if (textures.running)
      return textures.total ? std::to_string(100 * textures.done / textures.total) + " %" : "Starting";
    if (textures.ready && textures.same)
      return "Done (x" + std::to_string(textures.scale) + ")";
    return textures.started ? "Resume" : textures.ready ? "Again" : "Start";
  case kVsync: return on_off(v.vsync);
  case kCounter: return v.osd ? "Full details" : on_off(v.fps);
  case kNewEffects: return v.wait_effects ? "Wait" : "Don't wait";
  case kOutput: return game.mono ? "Mono" : "Stereo";
  case kCredits:
  case kNotice: return "View";
  case kMapping: return "Change";
  case kVersion: return GATCHA_VERSION;
  default: return "";
  }
}

std::string Menu::help_text(int item, const Values& v) const {
  using Problem = Textures::Problem;
  if (is_rumble(item))
    return "The controller shakes when you take a heavy hit. Uses a little more battery.";
  if (confirms(item) && confirm_)
    return item == kQuit ? "Press A again to quit. Anything you have not saved is lost." : "Press A again to reset.";
  const std::string later = in_tv_ ? "" : " You will hear it when you go back to the game.";
  switch (item) {
  case kScreen:
    if (always_fullscreen)
      return "In Steam's Game Mode, games always fill the screen.";
    return "Fullscreen fills the screen. In a window you can see other things too; the game runs the same.";
  case kResolution: return "Higher means finer edges. In exchange it uses more battery and may run slower.";
  case kGraphics: return "Now using " + graphics_in_use + ". If the picture looks wrong, try another one. It changes the next time you open the game.";
  case kVsync: return "On: the picture does not tear. Off: buttons may respond slightly sooner, but you may see tearing.";
  case kCounter: return "Shows how many frames per second the game runs at. Full details also with F1 or Select + R1.";
  case kNewEffects: return "Wait: everything shows, with a short pause the first time. Don't wait: no pause, but things may be missing for a moment.";
  case kWidescreen: return "Will show more of the stage at the sides: 16:9 on a TV or monitor, 16:10 on the Steam Deck.";
  case kModernFont: return "Will draw messages and battle numbers with a cleaner, modern font. The original stays the default.";
  case kSmoothEdges: return "Will soften jagged edges and keep far away floors sharp.";
  case kHighFps: return "Will add in-between frames for smoother motion on fast screens. The game speed stays the same.";
  case kMapping:
    return kButtonMapping ? "Choose what each button does, on your controller and on the keyboard and mouse."
                          : "Will let you choose what each button does, on the controller and on the keyboard.";
  case kIcons: return "Will show your own controller's buttons in the game: Xbox, PlayStation, Switch or Steam Deck.";
  case kGyro: return "Will let you aim by tilting the Steam Deck or a controller with a gyroscope.";
  case kLanguage: return "Will translate the game into Spanish, on your own machine and from your own disc.";
  case kAchievements: return "Will unlock achievements as you play, through RecompLauncher.";
  case kSkipIntro: return "Will go straight to the title screen, without the logos and the opening video.";
  case kTextures:
    if (v.hd && !textures.ready)
      return "Not made yet: choose Make HD textures.";
    return "Sharper stages, robots and pictures. In exchange it uses more graphics memory.";
  case kModel: return "Mix takes more care of drawings; PBRify only treats everything the same. If you change it, make them again.";
  case kMake:
    if (textures.running)
      return (textures.total ? std::to_string(textures.done) + " / " + std::to_string(textures.total) + ". " : "") +
             "The game waits. If you cancel, it resumes later where it stopped.";
    if (textures.problem == Problem::NoSpace)
      return "Not enough disk space: " + std::to_string(textures.missing_mb) + " MB more.";
    if (textures.problem == Problem::NoGpu)
      return "A graphics card with Vulkan is needed.";
    if (textures.problem == Problem::Failed)
      return "They could not be finished. Try again: it resumes where it stopped.";
    return std::string("Made once, from your own disc. Takes a few minutes and about ") + (textures.scale == 4 ? "800 MB." : "200 MB.") +
           (textures.battery ? " You are on battery: better plugged in." : textures.ready && !textures.same ? " They replace the current ones." : "");
  case kText: return "Clean edges on text and HUD. Off leaves them blurry, as on the console.";
  case kOutput: return "Stereo: you hear which side things come from. Mono: same on both sides; good with one speaker.";
  case kMusic: return "Only the music. At zero, silence." + later;
  case kEffects: return "Shots, hits and menus. Too low and it is harder to hear an attack coming." + later;
  case kVoices: return "What the characters say." + later;
  case kCredits: return "The original Gotcha Force staff credits. Press B there to come back.";
  case kNotice: return "The notice from the first start: where to report problems and where the logs are.";
  case kResetAll: return "Puts every tab back as it came. Your saves are not touched.";
  case kVersion: return "Gatcha Force " GATCHA_VERSION ", commit " GATCHA_COMMIT ". Please include it when you report a problem.";
  case kQuit: return "Closes the game. Anything you have not saved is lost.";
  default: return "Puts this tab back as it came. The others stay as they are.";
  }
}

// Las medidas son las de la maqueta, de 771x636. La imagen del juego es de 640x448, centrada en la ventana, y la pantalla de
// la tele ocupa en ella x 91-553,6 e y 32,3-413,6 (medido en una captura).
void Menu::draw(const Values& values, uint32_t auto_text) const {
  if (!open())
    return;
  constexpr float W = 771, H = 636;
  ImDrawList& list = *ImGui::GetForegroundDrawList();
  const ImVec2 window = ImGui::GetIO().DisplaySize;
  const float image = std::min(window.x / 640, window.y / 448), s = image * (in_tv_ ? .6f : .54f);
  const float left = window.x / 2 + (in_tv_ ? (91 - 320) * image : -385.5f * s);
  const float top = window.y / 2 + (in_tv_ ? (32.3f - 224) * image : -320 * s);
  const auto at = [&](float x, float y) { return ImVec2(left + x * s, top + y * s); };
  const auto fill = [&](float x, float y, float w, float h, ImU32 color, float round = 0, ImDrawFlags corners = 0) {
    list.AddRectFilled(at(x, y), at(x + w, y + h), color, round * s, corners);
  };
  const auto shade = [&](float x, float y, float w, float h, ImU32 a, ImU32 b, bool across = false) {
    list.AddRectFilledMultiColor(at(x, y), at(x + w, y + h), a, across ? b : a, b, across ? a : b);
  };
  ImFont* title = title_ ? title_ : ImGui::GetFont();
  ImFont* plain = font_ ? font_ : ImGui::GetFont();
  const auto width = [&](ImFont* f, float size, const std::string& t) { return f->CalcTextSizeA(size, FLT_MAX, 0, t.c_str()).x; };
  // Centrado en vertical en `y`. `align`: 0, desde x; 1, hasta x.
  const auto text = [&](ImFont* f, float x, float y, float size, ImU32 color, const std::string& t, float align = 0, bool shadow = false) {
    const ImVec2 p = at(x - width(f, size, t) * align, y - size / 2);
    if (shadow)
      list.AddText(f, size * s, {p.x + 2 * s, p.y + 2 * s}, IM_COL32(0, 0, 0, 255), t.c_str());
    list.AddText(f, size * s, p, color, t.c_str());
  };
  constexpr ImU32 kGlass = IM_COL32(5, 6, 7, 255), kWhite = IM_COL32(255, 255, 255, 255), kLabel = IM_COL32(37, 208, 59, 255),
                  kChosen = IM_COL32(77, 255, 95, 255), kValue = IM_COL32(232, 205, 24, 255), kBar = IM_COL32(40, 63, 112, 255),
                  kTab = IM_COL32(29, 42, 69, 255), kHelp = IM_COL32(37, 201, 232, 255), kGray = IM_COL32(122, 130, 145, 255);
  const auto now = Clock::now();

  if (!in_tv_) {  // en cualquier otro sitio, el juego más oscuro y la tele alrededor
    list.AddRectFilled({0, 0}, window, IM_COL32(0, 0, 0, 115));
    fill(-53, -54, 877, 748, IM_COL32(50, 53, 63, 255), 20);
    fill(-16, -16, 803, 668, IM_COL32(12, 13, 17, 255), 10);
    fill(-16, 652, 803, 9, IM_COL32(90, 95, 104, 255));
    text(title, 386, 676, 17, IM_COL32(123, 130, 144, 255), "GATCHA FORCE", .5f);
    list.AddCircleFilled(at(773, 676), 4.5f * s, IM_COL32(255, 51, 51, 255));
  }
  fill(0, 0, W, H, kGlass);

  // Tubo: el punto se hace línea y la línea, pantalla. Al apagar, al revés.
  float flash = 0;
  if (state_ == State::Opening || state_ == State::Closing) {
    const int n = int((now - since_) / kTubeStep);
    if (state_ == State::Closing || n < kTubeSteps) {
      const auto t = kTube[state_ == State::Closing ? std::max(0, kTubeSteps - 1 - n) : n];
      if (state_ == State::Opening || n < kTubeSteps) {
        const float glow = t.h < 20 ? 8.f : 0.f;
        if (glow > 0 && t.w < W)
          fill((W - t.w) / 2 - glow, (H - t.h) / 2 - glow, t.w + 2 * glow, t.h + 2 * glow, IM_COL32(187, 221, 255, 70), t.h / 2 + glow);
        fill((W - t.w) / 2, (H - t.h) / 2, t.w, t.h, IM_COL32(255, 255, 255, t.h == H ? 204 : 255), t.h < 20 ? t.h / 2 : 0);
      }
      return;
    }
    flash = kFlash[std::min(n - kTubeSteps, kFlashSteps - 1)];
  }
  const auto lines = [&] {  // líneas de barrido: la mitad de cada cuatro píxeles
    const float period = std::max(2.f, std::round(4 * s)), dark = std::floor(period / 2);
    for (float y = std::round(top) + period - dark; y < top + H * s; y += period)
      list.AddRectFilled({left, y}, {left + W * s, y + dark}, IM_COL32(0, 0, 0, 68));
  };
  if (now < snow_until_) {
    constexpr int kColumns = 97, kRows = 80;
    uint32_t seed = uint32_t(now.time_since_epoch() / std::chrono::milliseconds(40)) * 2654435761u | 1;
    for (int y = 0; y < kRows; ++y)
      for (int x = 0; x < kColumns; ++x) {
        seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
        const int c = int(seed >> 24) * 210 / 255;
        fill(float(x) * W / kColumns, float(y) * H / kRows, W / kColumns, H / kRows, IM_COL32(c, c, c, 255));
      }
    text(title, W - 30, 46, 80, IM_COL32(25, 224, 48, 255), "CH " + std::to_string(channel_ + 1), 1, true);
    lines();
    return;
  }

  shade(0, 0, W, H * .42f, IM_COL32(12, 15, 19, 255), IM_COL32(29, 35, 43, 255));
  shade(0, H * .42f, W, H * .58f, IM_COL32(29, 35, 43, 255), IM_COL32(12, 15, 19, 255));

  // Pestañas y canal.
  const float tab = (599 - 6 * 3) / 4.f;
  for (int i = 0; i < kChannels; ++i) {
    const bool on = i == channel_;
    const float x = 30 + float(i) * (tab + 6);
    fill(x, 22, tab, 40, on ? kValue : kTab, 7, ImDrawFlags_RoundCornersTop);
    const std::string n = "CH " + std::to_string(i + 1), name = kChannelNames[i];
    const float a = width(title, 15, n), start = x + (tab - a - 7 - width(title, 20, name)) / 2;
    text(title, start, 42, 15, on ? IM_COL32(107, 91, 0, 255) : IM_COL32(111, 128, 166, 255), n);
    text(title, start + a + 7, 42, 20, on ? IM_COL32(27, 21, 0, 255) : IM_COL32(143, 160, 196, 255), name);
  }
  text(title, W - 30, 39, 46, IM_COL32(39, 227, 60, 255), "CH " + std::to_string(channel_ + 1), 1, true);
  fill(30, 66, W - 60, 4, kValue);

  // Filas, o la página de los botones.
  const std::vector<int> rows = items();
  const int count = int(rows.size());
  const int current = mapping_ ? row_ : textures.running ? int(std::find(rows.begin(), rows.end(), kMake) - rows.begin()) : std::min(row_, count - 1);
  const auto screw = [&](float y) {
    const ImVec2 c = at(48, y);
    list.AddCircleFilled(c, 21 * s, IM_COL32(16, 16, 10, 255));
    list.AddCircleFilled(c, 18 * s, kValue);
    for (const float d : {-8.f, 8.f})
      list.AddLine({c.x - 8 * s, c.y - d * s}, {c.x + 8 * s, c.y + d * s}, IM_COL32(122, 106, 0, 255), 8 * s);
  };
  if (mapping_) {
    constexpr const char* kDevices[] = {"Controller", "Keyboard and mouse"};
    text(title, 76, 95, 22, device_ == 0 ? kValue : kGray, kDevices[0]);
    text(title, 76 + width(title, 22, kDevices[0]) + 28, 95, 22, device_ == 1 ? kValue : kGray, kDevices[1]);
    constexpr float kRow = 40, kCell = 158, kCellGap = 8;
    for (int i = 0; i <= kPadActions; ++i) {
      const float y = 116 + float(i) * kRow, mid = y + kRow / 2;
      const bool on = i == current;
      if (on) {
        fill(30, y, W - 60, kRow, kBar, 20);
        screw(mid);
      }
      text(title, 76, mid, 24, on ? kChosen : kLabel, i < kPadActions ? kActionNames[i] : "Reset these buttons", 0, true);
      if (i == kPadActions) {
        if (on && confirm_)
          text(title, W - 46, mid, 24, kValue, "Are you sure?", 1, true);
        break;
      }
      for (int c = 0; c < ButtonMap::kSlots; ++c) {
        const float x = W - 42 - kCell * float(ButtonMap::kSlots - c) - kCellGap * float(ButtonMap::kSlots - 1 - c);
        const bool chosen = on && c == slot_, waiting = chosen && listening_;
        fill(x, y + 4, kCell, kRow - 8, chosen ? kValue : IM_COL32(10, 11, 13, 160), 9);
        const std::string name = waiting ? "Press..." : device_ == 0 && !buttons.controller ? "-" : buttons.names[size_t(device_)][size_t(i)][size_t(c)];
        const float fit = std::min(21.f, 21.f * (kCell - 14) / std::max(1.f, width(title, 21, name)));
        text(title, x + kCell / 2, mid, fit, chosen ? IM_COL32(27, 21, 0, 255) : kValue, name, .5f);
      }
    }
  } else {
    const bool dense = count > 7;
    const float row = dense ? 40.f : 54.f, size = dense ? 25.f : 28.f;
    // Las que no caben, desplazando la lista con la elegida en el centro.
    constexpr int kVisible = 10;
    const int shown = std::min(count, kVisible), first = std::clamp(current - shown / 2, 0, count - shown);
    if (count > shown) {
      const float track = float(shown) * row - 8, step = track / float(count);
      fill(W - 21, 81, 5, track, kTab, 2.5f);
      fill(W - 21, 81 + float(first) * step, 5, float(shown) * step, kValue, 2.5f);
    }
    for (int i = first; i < first + shown; ++i) {
      const int item = rows[size_t(i)];
      const float y = 77 + float(i - first) * row, mid = y + row / 2;
      const bool off = locked(item) && item != kVersion;
      const bool on = i == current;
      if (on) {
        fill(30, y, W - 60, row, kBar, 20);
        screw(mid);
      }
      text(title, 76, mid, size, off ? kGray : on ? kChosen : kLabel, kNames[item], 0, true);
      const bool arrows = on && !locked(item) && !confirms(item) && item != kMake && item != kCredits && item != kNotice && item != kMapping;
      const float right = W - 46 - (arrows ? 22 : 0);
      float used = 0;
      if (is_volume(item)) {
        constexpr float kBlock = 8, kGap = 4, kNumber = 58;
        constexpr int kBlocks = GameOptions::kMaxVolume / kVolumeStep;
        const int volume = game.volume[size_t(item - kMusic)];
        used = kNumber + float(kBlocks) * (kBlock + kGap) - kGap;
        for (int b = 0; b < kBlocks; ++b) {
          const bool lit = b * kVolumeStep < volume;
          const float h = lit ? 25.f : 5.f;
          fill(right - used + float(b) * (kBlock + kGap), mid - h / 2, kBlock, h, lit ? IM_COL32(37, 224, 58, 255) : IM_COL32(31, 58, 37, 255));
        }
        text(title, right, mid, size, kValue, std::to_string(volume), 1, true);
      } else {
        const std::string value = value_text(item, values, auto_text);
        used = width(title, size, value);
        text(title, right, mid, size, off ? kGray : kValue, value, 1, true);
      }
      if (arrows) {
        const float a = right + 10, b = right - used - 10;
        list.AddTriangleFilled(at(a, mid - 6), at(a + 11, mid), at(a, mid + 6), kValue);
        list.AddTriangleFilled(at(b, mid - 6), at(b, mid + 6), at(b - 11, mid), kValue);
      }
      if (item == kMake && textures.running && textures.total) {
        fill(76, y + row - 6, W - 122, 4, kGlass);
        fill(76, y + row - 6, (W - 122) * float(textures.done) / float(textures.total), 4, kValue);
      }
    }
  }

  // Ayuda: «P», el canal y la fila, como en el teletexto.
  fill(0, H - 142, W, 86, IM_COL32(0, 0, 0, 255));
  fill(0, H - 142, W, 3, kHelp);
  const std::string page = "P" + std::to_string((channel_ + 1) * 100 + current + 1);
  const float tag = width(title, 17, page) + 18;
  fill(30, H - 131, tag, 22, kHelp);
  text(title, 39, H - 120, 17, IM_COL32(0, 0, 0, 255), page);
  const int item = mapping_ ? int(kMapping) : rows[size_t(current)];
  std::string help = help_text(item, values);
  if (mapping_) {
    if (listening_)
      help = device_ == 0 ? "Press the new button on your controller." : "Press the new key or mouse button.";
    else if (!message_.empty())
      help = message_;
    else if (device_ == 0 && !buttons.controller)
      help = "No controller connected.";
    else if (current == kPadActions)
      help = confirm_ ? "Press A again to reset." : std::string("Puts the buttons of ") + (device_ == 0 ? "this controller" : "the keyboard and mouse") + " back as they came.";
    else
      help = "Two buttons for each action. In menus you always move with the stick, the D-pad or the arrows, and this menu never changes.";
  }
  float x = 30 + tag + 10, y = H - 120;
  for (size_t p = 0; p < help.size();) {
    const size_t e = std::min(help.find(' ', p), help.size());
    const std::string word = help.substr(p, e - p);
    const float w = width(plain, 19, word);
    if (x + w > W - 30) {
      x = 30;
      y += 25;
    }
    text(plain, x, y, 19, kWhite, word);
    x += w + width(plain, 19, " ");
    p = e + 1;
  }

  // Pie: los botones.
  fill(0, H - 56, W, 56, IM_COL32(22, 24, 29, 255));
  struct Button { const char *key, *what; ImU32 color; };
  const bool act_only = confirms(item) || item == kMake || item == kCredits || item == kNotice || item == kMapping;
  std::vector<Button> keys;
  if (textures.running)
    keys = {{"B", "Cancel", IM_COL32(190, 48, 48, 255)}};
  else if (listening_)
    keys = {{device_ == 0 ? "View" : "Esc", "Leave as it was", IM_COL32(59, 62, 72, 255)}};
  else if (mapping_)
    keys = {{"A", current == kPadActions ? "Select" : "Change", IM_COL32(29, 146, 60, 255)}, {"Y", "Clear", IM_COL32(59, 62, 72, 255)},
            {"L1 R1", device_ == 0 ? "Keyboard" : "Controller", IM_COL32(59, 62, 72, 255)}, {"B", "Back", IM_COL32(190, 48, 48, 255)}};
  else
    keys = {{"A", act_only ? "Select" : "Change", IM_COL32(29, 146, 60, 255)}, {"L1 R1", "Channel", IM_COL32(59, 62, 72, 255)}, {"B", "Back", IM_COL32(190, 48, 48, 255)}};
  if (!textures.running && !mapping_ && locked(item))
    keys.erase(keys.begin());
  if (mapping_ && !listening_ && current == kPadActions)  // en restaurar no hay nada que quitar
    keys.erase(keys.begin() + 1);
  const auto cap = [&](const Button& b) { return std::max(36.f, width(title, 17, b.key) + 18); };
  float total = 28 * float(keys.size() - 1);
  for (const Button& b : keys)
    total += cap(b) + 8 + width(title, 19, b.what);
  x = (W - total) / 2;
  for (const Button& b : keys) {
    const float w = cap(b);
    fill(x, H - 44, w, 32, IM_COL32(10, 11, 13, 255), 9);
    fill(x, H - 44, w, 28, b.color, 9);
    text(title, x + w / 2, H - 30, 17, kWhite, b.key, .5f);
    text(title, x + w + 8, H - 28, 19, IM_COL32(201, 206, 216, 255), b.what);
    x += w + 8 + width(title, 19, b.what) + 28;
  }

  if (channel_ == kExtras) {
    text(plain, W - 30, H - 71, 17, IM_COL32(150, 160, 180, 255), "Gatcha Force " GATCHA_VERSION " - " GATCHA_COMMIT, 1);
  }

  lines();
  constexpr ImU32 kEdge = IM_COL32(0, 0, 0, 110), kNone = IM_COL32(0, 0, 0, 0);
  shade(0, 0, W, 40, kEdge, kNone);
  shade(0, H - 40, W, 40, kNone, kEdge);
  shade(0, 0, 40, H, kEdge, kNone, true);
  shade(W - 40, 0, 40, H, kNone, kEdge, true);
  if (flash > 0)
    fill(0, 0, W, H, IM_COL32(255, 255, 255, int(flash * 255)));
}

}  // namespace gatcha
