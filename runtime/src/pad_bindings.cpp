#include "pad_bindings.hpp"

#include <aurora/pad.hpp>

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <vector>

namespace gatcha::pad_bindings {
namespace {
using aurora::binding::Binding;
using aurora::binding::PhysicalInput;
using aurora::pad::ProfileTarget;
using Axis = PhysicalInput::GamepadAxis;

constexpr const char* kLetters[kPadActions] = {"A", "B", "X", "Y", "R", "Z", "L", "Start"};

ProfileTarget target(int device) {
  return device == kKeyboard ? ProfileTarget::keyboard(0) : ProfileTarget::controller(aurora::pad::port_controller(0));
}

aurora::binding::ControlId control(int action) {
  const auto& c = aurora::pad::controls();
  const aurora::binding::ControlId ids[kPadActions] = {c.a, c.b, c.x, c.y, c.r, c.z, c.l, c.start};
  return ids[action];
}

// El gatillo analógico de L y R; ninguno en los demás.
aurora::binding::ControlId analog(int action) {
  const auto& c = aurora::pad::controls();
  return action == kActionL ? c.triggerL : action == kActionR ? c.triggerR : aurora::binding::kInvalidControlId;
}

ButtonCode code_of(const PhysicalInput& input) {
  return input.control.match(
      [](PhysicalInput::Key k) { return button_code(ButtonKind::Key, uint32_t(k.scancode)); },
      [](PhysicalInput::MouseButton m) { return button_code(ButtonKind::Mouse, m.button); },
      [](PhysicalInput::GamepadButton b) { return button_code(ButtonKind::Gamepad, uint32_t(b.button)); },
      [](Axis a) { return button_code(ButtonKind::Trigger, uint32_t(a.axis)); });
}

Binding binding_of(ButtonCode code) {
  const uint32_t n = button_number(code);
  Binding b;
  switch (button_kind(code)) {
  case ButtonKind::Key: b.input.control = PhysicalInput::Key{SDL_Scancode(n)}; break;
  case ButtonKind::Mouse: b.input.control = PhysicalInput::MouseButton{uint8_t(n)}; break;
  case ButtonKind::Gamepad: b.input.control = PhysicalInput::GamepadButton{SDL_GamepadButton(n)}; break;
  case ButtonKind::Trigger: b.input.control = Axis{SDL_GamepadAxis(n), Axis::Direction::Positive}; break;
  }
  return b;
}

std::vector<ButtonCode> codes(int device, aurora::binding::ControlId id) {
  std::vector<ButtonCode> out;
  for (const Binding& b : aurora::pad::bindings_for_control(target(device), id))
    out.push_back(code_of(b.input));
  return out;
}

void write(int device, const ButtonMap& before, const ButtonMap& after) {
  const ProfileTarget to = target(device);
  // Los gatillos analógicos, antes: aurora saca de ellos L y R mientras no tengan botón propio.
  for (int action : {int(kActionL), int(kActionR)}) {
    std::vector<ButtonCode> list = codes(device, analog(action));
    const auto& own = after.slot[size_t(action)];
    std::erase_if(list, [&](ButtonCode c) {  // un gatillo que ahora es de otra acción
      if (std::ranges::find(own, c) != own.end())
        return false;
      return std::ranges::any_of(after.slot, [&](const auto& s) { return std::ranges::find(s, c) != s.end(); }) ||
             std::ranges::find(before.slot[size_t(action)], c) != before.slot[size_t(action)].end();
    });
    for (ButtonCode c : own)
      if (c != 0 && button_kind(c) == ButtonKind::Trigger && std::ranges::find(list, c) == list.end())
        list.push_back(c);
    std::vector<Binding> bindings;
    for (ButtonCode c : list)
      bindings.push_back(binding_of(c));
    aurora::pad::set_binding(to, analog(action), std::move(bindings));
  }
  for (int action = 0; action < kPadActions; ++action) {
    const auto& now = after.slot[size_t(action)];
    if (now == before.slot[size_t(action)])
      continue;
    std::vector<Binding> bindings;
    for (ButtonCode c : now)
      if (c != 0)
        bindings.push_back(binding_of(c));
    aurora::pad::set_binding(to, control(action), std::move(bindings));
  }
  if (!aurora::pad::save_profiles())
    std::fprintf(stderr, "[botones] no se guardan\n");
}

// Mover, el stick C, la cruceta y las teclas de los menús.
bool reserved(ButtonCode code) {
  const int n = int(button_number(code));
  if (button_kind(code) == ButtonKind::Key) {
    constexpr int kKeys[] = {SDL_SCANCODE_W, SDL_SCANCODE_A, SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_T, SDL_SCANCODE_F,
                             SDL_SCANCODE_G, SDL_SCANCODE_H, SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT,
                             SDL_SCANCODE_RIGHT, SDL_SCANCODE_F1, SDL_SCANCODE_F2, SDL_SCANCODE_LGUI, SDL_SCANCODE_RGUI};
    return std::ranges::find(kKeys, n) != std::end(kKeys);
  }
  return button_kind(code) == ButtonKind::Gamepad &&
         (n == SDL_GAMEPAD_BUTTON_GUIDE || (n >= SDL_GAMEPAD_BUTTON_DPAD_UP && n <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT));
}
}  // namespace

bool connected(int device) { return device == kKeyboard || aurora::pad::port_controller(0) != aurora::input::kInvalidSourceId; }

ButtonMap read(int device) {
  ButtonMap map;
  if (!connected(device))
    return map;
  for (int action = 0; action < kPadActions; ++action) {
    std::vector<ButtonCode> list = codes(device, control(action));
    if (list.empty() && analog(action) != aurora::binding::kInvalidControlId)
      list = codes(device, analog(action));
    auto& slot = map.slot[size_t(action)];
    std::copy_n(list.begin(), std::min(list.size(), slot.size()), slot.begin());
  }
  return map;
}

std::string assign(int device, int action, int slot, ButtonCode code) {
  if (!connected(device))
    return "Connect a controller first.";
  const ButtonMap before = read(device);
  ButtonMap after = before;
  int other = action;
  const auto result = after.assign(action, slot, code, other);
  if (result == ButtonMap::Result::Taken)
    return name(code) + " is the only button for " + kLetters[other] + ". Change that one first.";
  write(device, before, after);
  std::printf("[botones] %s %s = %s\n", device == kKeyboard ? "teclado" : "mando", kLetters[action], name(code).c_str());
  std::fflush(stdout);
  if (result == ButtonMap::Result::Swapped)
    return std::string("Done. ") + kLetters[other] + " now uses " + name(before.slot[size_t(action)][size_t(slot)]) + ".";
  return "Done.";
}

std::string clear(int device, int action, int slot) {
  const ButtonMap before = read(device);
  ButtonMap after = before;
  if (!after.clear(action, slot))
    return "Each action needs at least one button.";
  if (after == before)
    return "";
  write(device, before, after);
  return "Cleared.";
}

void reset(int device) {
  if (!connected(device))
    return;
  aurora::pad::reset_to_defaults(target(device));
  if (!aurora::pad::save_profiles())
    std::fprintf(stderr, "[botones] no se guardan\n");
}

std::string name(ButtonCode code) {
  const int n = int(button_number(code));
  if (code == 0)
    return "-";
  switch (button_kind(code)) {
  case ButtonKind::Key: {
    const std::string layout = SDL_GetKeyName(SDL_GetKeyFromScancode(SDL_Scancode(n), SDL_KMOD_NONE, false));
    const bool plain = !layout.empty() && std::ranges::all_of(layout, [](char c) { return c >= ' ' && c <= '~'; });
    return plain ? layout : SDL_GetScancodeName(SDL_Scancode(n));  // la letra del menú no tiene todos los signos
  }
  case ButtonKind::Mouse: return n == SDL_BUTTON_LEFT ? "Left mouse" : n == SDL_BUTTON_RIGHT ? "Right mouse" : n == SDL_BUTTON_MIDDLE ? "Middle mouse" : "Mouse " + std::to_string(n);
  case ButtonKind::Trigger: return n == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? "L2" : "R2";
  case ButtonKind::Gamepad: break;
  }
  if (n <= SDL_GAMEPAD_BUTTON_NORTH) {
    SDL_Gamepad* pad = SDL_GetGamepadFromID(aurora::input::gamepad_for_source(aurora::pad::port_controller(0)));
    switch (pad ? SDL_GetGamepadButtonLabel(pad, SDL_GamepadButton(n)) : SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN) {
    case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
    case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
    case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
    case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cross";
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Circle";
    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Square";
    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle";
    default: break;
    }
  }
  switch (n) {
  case SDL_GAMEPAD_BUTTON_SOUTH: return "Bottom";
  case SDL_GAMEPAD_BUTTON_EAST: return "Right";
  case SDL_GAMEPAD_BUTTON_WEST: return "Left";
  case SDL_GAMEPAD_BUTTON_NORTH: return "Top";
  case SDL_GAMEPAD_BUTTON_BACK: return "View";
  case SDL_GAMEPAD_BUTTON_START: return "Start";
  case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "L3";
  case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "R3";
  case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "L1";
  case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "R1";
  case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1: return "R4";
  case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1: return "L4";
  case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2: return "R5";
  case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2: return "L5";
  case SDL_GAMEPAD_BUTTON_TOUCHPAD: return "Touchpad";
  default: return "Button " + std::to_string(n);
  }
}

std::optional<Heard> heard(int device, const SDL_Event& e) {
  static bool trigger[2] = {};  // un gatillo cuenta cuando pasa de suelto a pulsado
  std::optional<ButtonCode> code;
  const auto mine = [&](SDL_JoystickID which) { return which == aurora::input::gamepad_for_source(aurora::pad::port_controller(0)); };
  if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && mine(e.gaxis.which) &&
      (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
    bool& down = trigger[e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER];
    const bool now = e.gaxis.value > (down ? 8000 : 16000);
    if (now && !down)
      code = button_code(ButtonKind::Trigger, e.gaxis.axis);
    down = now;
  }
  if (device == kController) {
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && mine(e.gbutton.which))
      code = button_code(ButtonKind::Gamepad, e.gbutton.button);
  } else {
    code.reset();
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat)
      code = button_code(ButtonKind::Key, uint32_t(e.key.scancode));
    else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.which != SDL_TOUCH_MOUSEID)
      code = button_code(ButtonKind::Mouse, e.button.button);
  }
  // Se puede dejar como estaba con cualquiera de los dos aparatos.
  if ((e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_ESCAPE) ||
      (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK))
    return Heard{.cancel = true};
  if (!code || *code == button_code(ButtonKind::Key, 0))
    return std::nullopt;
  return Heard{.code = *code, .reserved = reserved(*code)};
}

MenuInput::Pad raw_pad() {
  MenuInput::Pad pad;
  const auto add = [&](bool down, uint16_t bit) {
    if (down)
      pad.button |= bit;
  };
  if (const auto source = aurora::pad::port_controller(0); source != aurora::input::kInvalidSourceId) {
    const auto down = [&](SDL_GamepadButton b) { return aurora::input::raw_button_pressed(source, b); };
    SDL_Gamepad* gamepad = SDL_GetGamepadFromID(aurora::input::gamepad_for_source(source));
    // En los mandos con la forma del de GameCube, la B está a la izquierda.
    const bool west_b = gamepad && SDL_GetGamepadButtonLabel(gamepad, SDL_GAMEPAD_BUTTON_WEST) == SDL_GAMEPAD_BUTTON_LABEL_B;
    add(down(SDL_GAMEPAD_BUTTON_SOUTH), PAD_BUTTON_A);
    add(down(west_b ? SDL_GAMEPAD_BUTTON_WEST : SDL_GAMEPAD_BUTTON_EAST), PAD_BUTTON_B);
    add(down(SDL_GAMEPAD_BUTTON_NORTH), PAD_BUTTON_Y);
    add(down(SDL_GAMEPAD_BUTTON_START), PAD_BUTTON_START);
    add(down(SDL_GAMEPAD_BUTTON_DPAD_UP), PAD_BUTTON_UP);
    add(down(SDL_GAMEPAD_BUTTON_DPAD_DOWN), PAD_BUTTON_DOWN);
    add(down(SDL_GAMEPAD_BUTTON_DPAD_LEFT), PAD_BUTTON_LEFT);
    add(down(SDL_GAMEPAD_BUTTON_DPAD_RIGHT), PAD_BUTTON_RIGHT);
    add(down(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) || aurora::input::raw_axis(source, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > .5f, PAD_TRIGGER_L);
    add(aurora::input::raw_axis(source, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > .5f, PAD_TRIGGER_R);
    add(down(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER), PAD_TRIGGER_Z);
    pad.select = down(SDL_GAMEPAD_BUTTON_BACK);
    pad.x = int8_t(std::clamp(aurora::input::raw_axis(source, SDL_GAMEPAD_AXIS_LEFTX), -1.f, 1.f) * 127);
    pad.y = int8_t(std::clamp(aurora::input::raw_axis(source, SDL_GAMEPAD_AXIS_LEFTY), -1.f, 1.f) * -127);
  }
  const bool* keys = SDL_GetKeyboardState(nullptr);
  const auto key = [&](auto... k) { return (keys[k] || ...); };
  add(key(SDL_SCANCODE_RETURN, SDL_SCANCODE_K, SDL_SCANCODE_SPACE), PAD_BUTTON_A);
  add(key(SDL_SCANCODE_J, SDL_SCANCODE_BACKSPACE), PAD_BUTTON_B);
  add(key(SDL_SCANCODE_DELETE, SDL_SCANCODE_I), PAD_BUTTON_Y);
  add(key(SDL_SCANCODE_UP, SDL_SCANCODE_W), PAD_BUTTON_UP);
  add(key(SDL_SCANCODE_DOWN, SDL_SCANCODE_S), PAD_BUTTON_DOWN);
  add(key(SDL_SCANCODE_LEFT, SDL_SCANCODE_A), PAD_BUTTON_LEFT);
  add(key(SDL_SCANCODE_RIGHT, SDL_SCANCODE_D), PAD_BUTTON_RIGHT);
  return pad;
}

}  // namespace gatcha::pad_bindings
