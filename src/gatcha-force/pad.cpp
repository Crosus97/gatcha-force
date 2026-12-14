// SPDX-License-Identifier: GPL-3.0-or-later
// Mandos de gatcha-force. Ver pad.hpp.
//
// El perfil de GameCube lo escribe el generador de ModernGekko
// (lib/ModernGekko/tools/frontend_config.cpp, el "GameCube profile" de su
// lanzador), enlazado tal cual. Aquí solo se decide para qué mando y cuándo.

#include "pad.hpp"

#include <SDL3/SDL.h>
#include <stdlib.h>

#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "frontend_config.hpp"

namespace fs = std::filesystem;
namespace mgf = moderngekko::frontend;

namespace gatcha {
namespace {

// Atajo de salida: Back (View en Xbox y en la Deck, Share/Create en PlayStation,
// − en Switch) + LB, mantenidos 1 s (el segundo lo cuenta el parche de
// ModernGekko, patches/ModernGekko/0001-exit-hotkey.patch). Ninguno de los dos
// está en el perfil de GameCube, así que el juego no los ve nunca.
constexpr const char* kExitExpression = "`Back` & `Shoulder L`";
constexpr const char* kExitLabel = "Back + LB (View + LB en la Deck), mantener 1 s";
// Qué ficheros de Config/ escribió gatcha-force y con qué contenido: si el jugador
// los edita, el hash ya no coincide y no se vuelven a tocar.
constexpr const char* kMarkerName = "gatcha-force-pad.txt";
// Umbral de MixedTriggers en Dolphin (InputCommon/ControllerEmu/ControlGroup/
// MixedTriggers.cpp, "Threshold", 90 por defecto): a partir de ahí L/R digital.
constexpr double kTriggerClick = 0.90;

// Nombres de entrada del backend SDL de Dolphin
// (InputCommon/ControllerInterface/SDL/SDLGamepad.h, s_sdl_button_names).
constexpr std::array<const char*, 21> kButtonNames = {
    "Button S", "Button E",  "Button W",   "Button N",   "Back",     "Guide",    "Start",
    "Thumb L",  "Thumb R",   "Shoulder L", "Shoulder R", "Pad N",    "Pad S",    "Pad W",
    "Pad E",    "Misc 1",    "Paddle 1",   "Paddle 2",   "Paddle 3", "Paddle 4", "Touchpad"};
constexpr std::array<const char*, 6> kAxisNames = {"Left X",  "Left Y",    "Right X",
                                                   "Right Y", "Trigger L", "Trigger R"};

uint64_t Fnv1a(const std::string& data)
{
  uint64_t h = 0xCBF29CE484222325ull;
  for (unsigned char b : data)
    h = (h ^ b) * 0x100000001B3ull;
  return h;
}

std::string ReadText(const fs::path& p)
{
  std::ifstream f(p, std::ios::binary);
  std::ostringstream s;
  s << f.rdbuf();
  return s.str();
}

std::string Trim(std::string s)
{
  const auto b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos)
    return {};
  const auto e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

// Las mismas hints que pone el backend SDL de Dolphin
// (InputCommon/ControllerInterface/SDL/SDL.cpp) y moderngekko-run, para que
// los mandos se llamen igual aquí que dentro del juego.
void ApplySdlHints()
{
  setenv("SDL_GAMECONTROLLER_ALLOW_STEAM_VIRTUAL_GAMEPAD", "1", 0);
  SDL_SetHint(SDL_HINT_JOYSTICK_ENHANCED_REPORTS, "1");
  SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5_PLAYER_LED, "0");
  SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_COMBINE_JOY_CONS, "1");
  SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_VERTICAL_JOY_CONS, "0");
  SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_GAMECUBE, "1");
}

// Deja a SDL un momento para terminar de detectar los mandos.
void Settle()
{
  const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
  while (std::chrono::steady_clock::now() < end)
  {
    SDL_PumpEvents();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
}

struct PadInfo
{
  SDL_JoystickID id = 0;
  std::string name;
  std::string device;  // "SDL/<n>/<nombre>", como lo nombra Dolphin
  bool gamepad = false;
};

// Mismo orden y numeración que Dolphin: el número cuenta los dispositivos SDL
// con el mismo nombre, sean gamepad o no (igual que EnumerateControllers en
// lib/ModernGekko/tools/moderngekko_launcher.cpp).
std::vector<PadInfo> ListPads()
{
  std::vector<PadInfo> out;
  std::map<std::string, int> same_name;
  int count = 0;
  SDL_JoystickID* ids = SDL_GetJoysticks(&count);
  for (int i = 0; i < count; ++i)
  {
    PadInfo p;
    p.id = ids[i];
    p.gamepad = SDL_IsGamepad(p.id);
    const char* n = p.gamepad ? SDL_GetGamepadNameForID(p.id) : SDL_GetJoystickNameForID(p.id);
    p.name = (n && *n) ? n : "Unknown";
    p.device = "SDL/" + std::to_string(same_name[p.name]++) + "/" + p.name;
    out.push_back(std::move(p));
  }
  SDL_free(ids);
  return out;
}

std::map<std::string, std::string> ReadMarker(const fs::path& marker)
{
  std::map<std::string, std::string> m;
  std::istringstream in(ReadText(marker));
  std::string line;
  while (std::getline(in, line))
    if (const auto eq = line.find('='); eq != std::string::npos)
      m[Trim(line.substr(0, eq))] = Trim(line.substr(eq + 1));
  return m;
}

// Hash de las asignaciones de un .ini ("[sección] clave = valor", sin espacios
// sobrantes). Dolphin reescribe GCPadNew.ini al arrancar y quita las secciones
// vacías ([GCPad2] a [GCPad4]); eso no cuenta como un cambio del jugador.
std::string HashOf(const fs::path& p)
{
  std::istringstream in(ReadText(p));
  std::string line, section, canon;
  while (std::getline(in, line))
  {
    line = Trim(line);
    if (!line.empty() && line[0] == '[')
      section = line;
    else if (const auto eq = line.find('='); eq != std::string::npos)
      canon += section + Trim(line.substr(0, eq)) + "=" + Trim(line.substr(eq + 1)) + "\n";
  }
  char buf[17];
  std::snprintf(buf, sizeof buf, "%016llx", static_cast<unsigned long long>(Fnv1a(canon)));
  return buf;
}

bool WriteHotkeys(const fs::path& path, const std::string& device)
{
  std::ofstream f(path, std::ios::trunc);
  f << "[Hotkeys]\n"
    << "Device = " << device << "\n"
    << "General/Exit = " << kExitExpression << "\n";
  return static_cast<bool>(f);
}

std::string IniValue(const fs::path& path, const std::string& key)
{
  std::istringstream in(ReadText(path));
  std::string line;
  while (std::getline(in, line))
    if (const auto eq = line.find('='); eq != std::string::npos && Trim(line.substr(0, eq)) == key)
      return Trim(line.substr(eq + 1));
  return {};
}

}  // namespace

void PrepareControllers(const fs::path& user, const LogFn& log)
{
  const fs::path cfg = user / "Config";
  const fs::path pad_ini = cfg / "GCPadNew.ini";
  const fs::path hk_ini = cfg / "Hotkeys.ini";
  const fs::path marker = cfg / kMarkerName;
  std::error_code ec;
  fs::create_directories(cfg, ec);

  // 1. Qué mandos hay. SDL se cierra antes de arrancar el juego: no se lee
  //    nada en segundo plano.
  std::vector<PadInfo> pads;
  ApplySdlHints();
  if (!SDL_Init(SDL_INIT_GAMEPAD))
  {
    log(std::string("aviso: SDL no ha podido abrir los mandos: ") + SDL_GetError());
  }
  else
  {
    Settle();
    for (auto& p : ListPads())
    {
      log("mando detectado: " + p.device + (p.gamepad ? "" : " (SDL no lo reconoce como gamepad; no se usa)"));
      if (p.gamepad)
        pads.push_back(std::move(p));
    }
    SDL_Quit();
  }
  const auto connected = [&](const std::string& device) {
    for (const auto& p : pads)
      if (p.device == device)
        return true;
    return false;
  };

  // 2. GCPadNew.ini.
  auto hashes = ReadMarker(marker);
  const auto ours = [&](const fs::path& p) {
    return fs::is_regular_file(p) && hashes.count(p.filename().string()) &&
           hashes[p.filename().string()] == HashOf(p);
  };
  const std::string no_pad =
      "aviso: no hay ningún mando conectado. El juego arranca igual; conecta uno y vuelve a "
      "abrir el juego para crear el perfil.";
  // Dolphin crea GCPadNew.ini y Hotkeys.ini vacíos al arrancar: un fichero sin
  // Device cuenta como si no existiera.
  const std::string configured = mgf::ReadConfiguredController(user);
  std::string target;
  if (configured.empty())
  {
    if (pads.empty())
      log(no_pad);
    else
      target = pads.front().device;
  }
  else if (!connected(configured))
  {
    if (pads.empty())
      log("aviso: no hay ningún mando conectado. El juego arranca igual. Si conectas " + configured +
          " (el del perfil), funciona sin reiniciar; otro mando necesita volver a abrir el juego.");
    else if (ours(pad_ini))
    {
      log("el mando del perfil (" + configured + ") no está conectado; perfil nuevo para " +
          pads.front().device);
      target = pads.front().device;
    }
    else
      log("aviso: GCPadNew.ini es para " + configured +
          ", que no está conectado. Lo has editado tú, así que no se toca; bórralo para que se "
          "genere otro.");
  }
  else
  {
    log("perfil de mando: " + configured);
  }
  if (!target.empty())
  {
    std::string message;
    if (mgf::GenerateControllerConfig(user, target, &message))
    {
      log("perfil de GameCube creado para " + target + " (" + message + ")");
      hashes[pad_ini.filename().string()] = HashOf(pad_ini);
    }
    else
    {
      log("aviso: no se ha podido crear el perfil del mando: " + message);
      target.clear();
    }
  }
  const std::string device = !target.empty() ? target : mgf::ReadConfiguredController(user);

  // 3. Hotkeys.ini: el atajo de salida en el mismo mando que el perfil.
  if (!device.empty())
  {
    const std::string hk_device = IniValue(hk_ini, "Device");
    if (hk_device.empty() || (ours(hk_ini) && hk_device != device))
    {
      if (WriteHotkeys(hk_ini, device))
      {
        hashes[hk_ini.filename().string()] = HashOf(hk_ini);
        log(std::string("salir del juego con el mando: ") + kExitLabel);
      }
      else
        log("aviso: no se ha podido escribir " + hk_ini.string());
    }
  }
  if (!hashes.empty())
  {
    std::ofstream m(marker, std::ios::trunc);
    m << "# gatcha-force: ficheros de esta carpeta que ha escrito gatcha-force (hash FNV-1a de sus asignaciones).\n"
         "# Si cambias uno a mano, gatcha-force deja de tocarlo.\n";
    for (const auto& [file, hash] : hashes)
      m << file << '=' << hash << '\n';
  }

  // 4. config.ini de ModernGekko: el mando y el modo de ventana.
  auto config = mgf::LoadConfig(user, true);
  if (!config)
  {
    log("aviso: config.ini no es válido (" + config.error + "); no se cambia");
    return;
  }
  bool changed = false;
  if (!device.empty() && config.controller != device)
  {
    config.controller = device;
    config.controllers = {device};
    changed = true;
  }
  const char* mode = std::getenv("RECOMPLAUNCHER_MODE");
  const std::string mode_text = mode ? mode : "";
  if (mode_text == "bigpicture" || mode_text == "desktop")
  {
    const bool fullscreen = mode_text == "bigpicture";
    if (config.fullscreen != fullscreen)
    {
      config.fullscreen = fullscreen;
      changed = true;
    }
  }
  if (changed)
  {
    std::string error;
    if (!mgf::SaveConfig(user, config, &error))
      log("aviso: no se ha podido guardar config.ini: " + error);
  }
  log(std::string("ventana: ") + (config.fullscreen ? "pantalla completa" : "ventana") +
      (mode_text.empty() ? " (config.ini)" : " (RECOMPLAUNCHER_MODE=" + mode_text + ")"));
}

// ---------------------------------------------------------------------------
// --input-test

namespace {

// Control de GameCube del perfil ("Buttons/A") en palabras.
std::string GcName(const std::string& control)
{
  static const std::map<std::string, std::string> names = {
      {"Buttons/A", "A"},
      {"Buttons/B", "B"},
      {"Buttons/X", "X"},
      {"Buttons/Y", "Y"},
      {"Buttons/Z", "Z"},
      {"Buttons/Start", "START"},
      {"Main Stick/Up", "stick principal arriba"},
      {"Main Stick/Down", "stick principal abajo"},
      {"Main Stick/Left", "stick principal izquierda"},
      {"Main Stick/Right", "stick principal derecha"},
      {"C-Stick/Up", "stick C arriba"},
      {"C-Stick/Down", "stick C abajo"},
      {"C-Stick/Left", "stick C izquierda"},
      {"C-Stick/Right", "stick C derecha"},
      {"Triggers/L", "L digital (clic al 90 %)"},
      {"Triggers/R", "R digital (clic al 90 %)"},
      {"Triggers/L-Analog", "L analógico"},
      {"Triggers/R-Analog", "R analógico"},
      {"D-Pad/Up", "cruceta arriba"},
      {"D-Pad/Down", "cruceta abajo"},
      {"D-Pad/Left", "cruceta izquierda"},
      {"D-Pad/Right", "cruceta derecha"},
  };
  const auto it = names.find(control);
  return it != names.end() ? it->second : control;
}

bool IsDigitalTrigger(const std::string& control)
{
  return control == "Triggers/L" || control == "Triggers/R";
}

struct Profile
{
  std::string source;
  std::string device;
  std::multimap<std::string, std::string> by_input;  // entrada de Dolphin -> control GC
};

// Entradas que nombra una expresión de Dolphin: `entre comillas` o palabras
// sueltas (Start). Quita el dispositivo de `SDL/0/X:Button A`.
std::vector<std::string> ExpressionInputs(const std::string& expr)
{
  std::vector<std::string> out;
  for (size_t i = 0; i < expr.size();)
  {
    const char c = expr[i];
    if (c == '`')
    {
      const size_t end = expr.find('`', i + 1);
      if (end == std::string::npos)
        break;
      std::string token = expr.substr(i + 1, end - i - 1);
      if (const auto colon = token.rfind(':'); colon != std::string::npos)
        token = token.substr(colon + 1);
      out.push_back(token);
      i = end + 1;
    }
    else if (std::isalpha(static_cast<unsigned char>(c)))
    {
      size_t end = i;
      while (end < expr.size() && (std::isalnum(static_cast<unsigned char>(expr[end])) || expr[end] == '_'))
        ++end;
      if (end >= expr.size() || expr[end] != '(')
        out.push_back(expr.substr(i, end - i));
      i = end;
    }
    else
      ++i;
  }
  return out;
}

Profile ParseProfile(const fs::path& ini)
{
  Profile p;
  std::istringstream in(ReadText(ini));
  std::string line;
  bool in_pad1 = false;
  while (std::getline(in, line))
  {
    line = Trim(line);
    if (line.empty())
      continue;
    if (line[0] == '[')
    {
      in_pad1 = line == "[GCPad1]";
      continue;
    }
    if (!in_pad1)
      continue;
    const auto eq = line.find('=');
    if (eq == std::string::npos)
      continue;
    const std::string key = Trim(line.substr(0, eq));
    const std::string value = Trim(line.substr(eq + 1));
    if (key == "Device")
      p.device = value;
    else if (key.find('/') != std::string::npos && key.rfind("Rumble/", 0) != 0 &&
             key.find("Calibration") == std::string::npos)
      for (const auto& input : ExpressionInputs(value))
        p.by_input.emplace(input, key);
  }
  return p;
}

Profile LoadTestProfile(const fs::path& user)
{
  if (!user.empty() && fs::is_regular_file(user / "Config/GCPadNew.ini"))
  {
    Profile p = ParseProfile(user / "Config/GCPadNew.ini");
    p.source = (user / "Config/GCPadNew.ini").string();
    return p;
  }
  // Sin {data}: el perfil que generaría ModernGekko, en una carpeta temporal
  // que se borra en seguida.
  std::string tmpl = (fs::temp_directory_path() / "gatcha-force-input-test-XXXXXX").string();
  Profile p;
  if (char* dir = mkdtemp(tmpl.data()))
  {
    std::string message;
    if (mgf::GenerateControllerConfig(dir, "SDL/0/prueba", &message))
      p = ParseProfile(fs::path(dir) / "Config/GCPadNew.ini");
    std::error_code ec;
    fs::remove_all(dir, ec);
  }
  p.device.clear();
  p.source = "perfil por defecto de ModernGekko (sin --data)";
  return p;
}

const char* LabelText(SDL_GamepadButtonLabel label)
{
  switch (label)
  {
  case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
  case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
  case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
  case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
  case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cruz";
  case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Círculo";
  case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Cuadrado";
  case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triángulo";
  default: return nullptr;
  }
}

// Nombres con los que Dolphin reconoce un botón: el suyo ("Button S") y, para
// los cuatro de la cara, el de Xbox por posición ("Button A" es el de abajo;
// Gamepad::Button::IsMatchingName en SDLGamepad.cpp).
std::vector<std::string> ButtonInputNames(int button)
{
  std::vector<std::string> names;
  if (button >= 0 && button < static_cast<int>(kButtonNames.size()))
    names.push_back(kButtonNames[button]);
  switch (button)
  {
  case SDL_GAMEPAD_BUTTON_SOUTH: names.push_back("Button A"); break;
  case SDL_GAMEPAD_BUTTON_EAST: names.push_back("Button B"); break;
  case SDL_GAMEPAD_BUTTON_WEST: names.push_back("Button X"); break;
  case SDL_GAMEPAD_BUTTON_NORTH: names.push_back("Button Y"); break;
  default: break;
  }
  return names;
}

std::vector<std::string> ControlsFor(const Profile& profile, const std::vector<std::string>& inputs)
{
  std::vector<std::string> out;
  for (const auto& input : inputs)
  {
    const auto range = profile.by_input.equal_range(input);
    for (auto it = range.first; it != range.second; ++it)
      out.push_back(it->second);
  }
  return out;
}

std::string Join(const std::vector<std::string>& v)
{
  std::string s;
  for (const auto& x : v)
    s += (s.empty() ? "" : ", ") + x;
  return s;
}

std::string PadLabel(SDL_JoystickID id)
{
  const char* n = SDL_GetGamepadNameForID(id);
  return std::string("[") + (n ? n : "?") + "]";
}

void PrintPad(SDL_Gamepad* gp, const std::string& device)
{
  const SDL_GamepadType type = SDL_GetGamepadType(gp);
  const char* type_text = SDL_GetGamepadStringForType(type);
  const char* south = LabelText(SDL_GetGamepadButtonLabel(gp, SDL_GAMEPAD_BUTTON_SOUTH));
  std::printf("  %s\n", device.c_str());
  std::printf("    tipo SDL: %s, USB %04x:%04x%s\n", type_text ? type_text : "desconocido",
              SDL_GetGamepadVendor(gp), SDL_GetGamepadProduct(gp),
              south ? (std::string(", botón de abajo: ") + south).c_str() : "");
}

}  // namespace

int InputTest(const fs::path& user)
{
  ApplySdlHints();
  if (!SDL_Init(SDL_INIT_GAMEPAD))
  {
    std::fprintf(stderr, "SDL no ha podido abrir los mandos: %s\n", SDL_GetError());
    return 1;
  }
  const int v = SDL_GetVersion();
  std::printf("gatcha-force --input-test (SDL %d.%d.%d)\n", SDL_VERSIONNUM_MAJOR(v),
              SDL_VERSIONNUM_MINOR(v), SDL_VERSIONNUM_MICRO(v));
  if (const char* pad = std::getenv("RECOMPLAUNCHER_PAD"))
    std::printf("RECOMPLAUNCHER_PAD=%s\n", pad);

  const Profile profile = LoadTestProfile(user);
  std::printf("Perfil: %s%s\n", profile.source.c_str(),
              profile.device.empty() ? "" : (" (para " + profile.device + ")").c_str());

  Settle();
  const auto pads = ListPads();
  std::printf("Mandos detectados: %zu\n", pads.size());
  std::map<SDL_JoystickID, std::string> devices;
  std::map<SDL_JoystickID, SDL_Gamepad*> open;
  for (const auto& p : pads)
  {
    devices[p.id] = p.device;
    if (!p.gamepad)
    {
      std::printf("  %s\n    SDL no lo reconoce como gamepad: el juego no lo usa.\n", p.device.c_str());
      continue;
    }
    if (SDL_Gamepad* gp = SDL_OpenGamepad(p.id))
    {
      open[p.id] = gp;
      PrintPad(gp, p.device);
    }
  }
  if (pads.empty())
    std::printf("  ninguno. Conecta uno: aparecerá aquí sin reiniciar la prueba.\n");
  std::printf("\nPulsa botones y mueve sticks y gatillos. Para terminar: %s, o Ctrl+C.\n\n",
              kExitLabel);
  std::fflush(stdout);

  std::map<std::pair<SDL_JoystickID, int>, int> axis_state;
  std::map<SDL_JoystickID, std::pair<bool, bool>> exit_keys;  // Back, LB
  std::optional<std::chrono::steady_clock::time_point> exit_since;
  bool running = true;
  while (running)
  {
    SDL_Event e;
    if (SDL_WaitEventTimeout(&e, 50))
    {
      switch (e.type)
      {
      case SDL_EVENT_QUIT:
        running = false;
        break;
      case SDL_EVENT_GAMEPAD_ADDED:
        if (!open.count(e.gdevice.which))
        {
          // Recalcula el nombre de Dolphin con todos los conectados.
          for (const auto& p : ListPads())
            devices[p.id] = p.device;
          if (SDL_Gamepad* gp = SDL_OpenGamepad(e.gdevice.which))
          {
            open[e.gdevice.which] = gp;
            std::printf("Conectado:\n");
            PrintPad(gp, devices[e.gdevice.which]);
          }
        }
        break;
      case SDL_EVENT_GAMEPAD_REMOVED:
        if (auto it = open.find(e.gdevice.which); it != open.end())
        {
          std::printf("Desconectado: %s\n", devices[e.gdevice.which].c_str());
          SDL_CloseGamepad(it->second);
          open.erase(it);
          exit_keys.erase(e.gdevice.which);
        }
        break;
      case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      case SDL_EVENT_GAMEPAD_BUTTON_UP:
      {
        const bool down = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        const int button = e.gbutton.button;
        if (button == SDL_GAMEPAD_BUTTON_BACK)
          exit_keys[e.gbutton.which].first = down;
        if (button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)
          exit_keys[e.gbutton.which].second = down;
        if (!down)
          break;
        const auto names = ButtonInputNames(button);
        std::string label;
        if (auto it = open.find(e.gbutton.which); it != open.end())
          if (const char* l = LabelText(SDL_GetGamepadButtonLabel(
                  it->second, static_cast<SDL_GamepadButton>(button))))
            label = std::string(" (rotulado ") + l + ")";
        std::vector<std::string> gc;
        for (const auto& c : ControlsFor(profile, names))
          gc.push_back(GcName(c));
        std::string extra;
        if (button == SDL_GAMEPAD_BUTTON_BACK || button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)
          extra = "  [combinación de salida]";
        std::printf("%s botón `%s`%s -> %s%s\n", PadLabel(e.gbutton.which).c_str(),
                    names.empty() ? "?" : names.front().c_str(), label.c_str(),
                    gc.empty() ? "sin asignar en GameCube" : ("GameCube " + Join(gc)).c_str(),
                    extra.c_str());
        break;
      }
      case SDL_EVENT_GAMEPAD_AXIS_MOTION:
      {
        const int axis = e.gaxis.axis;
        if (axis < 0 || axis >= static_cast<int>(kAxisNames.size()))
          break;
        const int raw = e.gaxis.value;
        int bucket = 0;
        std::string input = kAxisNames[axis];
        if (axis >= 4)
        {
          const double value = raw / 32767.0;
          bucket = value >= kTriggerClick ? 2 : value >= 0.10 ? 1 : 0;
        }
        else
        {
          const double value = raw < 0 ? raw / 32768.0 : raw / 32767.0;
          bucket = value <= -0.5 ? -1 : value >= 0.5 ? 1 : 0;
          // Como Dolphin (Gamepad::Axis::GetName): en los ejes Y, el negativo de
          // SDL (arriba) se llama "+".
          bool negative = bucket < 0;
          if (axis % 2 == 1)
            negative = !negative;
          input += negative ? '-' : '+';
        }
        int& last = axis_state[{e.gaxis.which, axis}];
        const int previous = last;
        last = bucket;
        if (bucket == 0 || bucket == previous || (axis >= 4 && bucket < previous))
          break;
        std::vector<std::string> gc;
        // Gatillos: el analógico al empezar a pulsar y el digital al llegar al 90 %.
        for (const auto& c : ControlsFor(profile, {input}))
          if (axis < 4 || (IsDigitalTrigger(c) ? bucket == 2 : previous == 0))
            gc.push_back(GcName(c));
        const char* how = axis < 4 ? "" : bucket == 2 ? " a fondo" : " pulsado";
        std::printf("%s eje `%s`%s -> %s\n", PadLabel(e.gaxis.which).c_str(), input.c_str(), how,
                    gc.empty() ? "sin asignar en GameCube" : ("GameCube " + Join(gc)).c_str());
        break;
      }
      default:
        break;
      }
      std::fflush(stdout);
    }
    bool combo = false;
    for (const auto& [id, keys] : exit_keys)
      combo = combo || (keys.first && keys.second);
    if (!combo)
      exit_since.reset();
    else if (!exit_since)
      exit_since = std::chrono::steady_clock::now();
    else if (std::chrono::steady_clock::now() - *exit_since >= std::chrono::seconds(1))
    {
      std::printf("\nCombinación de salida reconocida: en el juego, aquí se cerraría.\n");
      running = false;
    }
  }
  for (auto& [id, gp] : open)
    SDL_CloseGamepad(gp);
  SDL_Quit();
  return 0;
}

}  // namespace gatcha
