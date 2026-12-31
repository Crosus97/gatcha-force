#include "menu.hpp"

#include <cstdlib>

namespace gatcha {
namespace {
constexpr uint16_t kLeft = 0x0001, kRight = 0x0002, kDown = 0x0004, kUp = 0x0008, kZ = 0x0010, kR = 0x0020,
                   kL = 0x0040, kA = 0x0100, kB = 0x0200, kY = 0x0800,
                   kStart = 0x1000;
constexpr auto kFirstRepeat = std::chrono::milliseconds(400), kNextRepeat = std::chrono::milliseconds(120);
constexpr auto kStall = std::chrono::milliseconds(100);
constexpr int kStickOn = 64, kStickOff = 40;  // de 127; dos umbrales para que no baile en el límite

// -1, 0 o 1. `last` es lo que daba antes.
int axis(int v, int last) {
  const int limit = last != 0 && (v > 0) == (last > 0) ? kStickOff : kStickOn;
  return v >= limit ? 1 : v <= -limit ? -1 : 0;
}
}  // namespace

MenuInput::Actions MenuInput::update(const Pad& pad, bool open, Clock::time_point now) {
  Actions out;
  if (pad.select && !select_)
    select_alone_ = true;
  if (pad.select && pad.button != 0)
    select_alone_ = false;
  if (!pad.select && select_)
    out.toggle = select_alone_ && pad.button == 0;
  select_ = pad.select;

  const uint16_t pressed = pad.button & uint16_t(~last_);
  last_ = pad.button;
  int dx = axis(pad.x, dx_), dy = -axis(pad.y, -dy_);
  if (std::abs(int(pad.x)) > std::abs(int(pad.y)))  // en diagonal, solo el eje que más se mueve
    dy = 0;
  else
    dx = 0;
  if (pad.button & (kLeft | kRight | kUp | kDown)) {
    dx = int((pad.button & kRight) != 0) - int((pad.button & kLeft) != 0);
    dy = dx != 0 ? 0 : int((pad.button & kDown) != 0) - int((pad.button & kUp) != 0);
  }
  const bool moved = dx != dx_ || dy != dy_;
  dx_ = dx;
  dy_ = dy;
  if (moved)
    repeat_ = now + kFirstRepeat;
  else if (now - seen_ > kStall)  // la ventana se ha quedado parada: ese tiempo no cuenta como botón mantenido
    repeat_ += now - seen_;
  seen_ = now;
  if (quiet_) {
    quiet_ = pad.button != 0 || pad.select || dx != 0 || dy != 0;
    select_alone_ = false;
    return {};
  }
  if (!open)
    return out;
  if (moved || now >= repeat_) {
    out.dx = dx;
    out.dy = dy;
    if (!moved)
      repeat_ = now + kNextRepeat;
  }
  out.accept = (pressed & (kA | kStart)) != 0;
  out.back = (pressed & kB) != 0;
  out.clear = (pressed & kY) != 0;
  if (!pad.select)  // Select + R1 es el contador
    out.channel = int((pressed & (kR | kZ)) != 0) - int((pressed & kL) != 0);
  return out;
}

MenuInput::Gate MenuInput::gate(const Pad& pad, bool open) {
  const bool centered = std::abs(int(pad.x)) < kStickOff && std::abs(int(pad.y)) < kStickOff;
  if (open) {
    was_open_ = true;
    return {0, false};
  }
  if (was_open_) {
    was_open_ = false;
    held_ = 0xFFFF;
    stick_held_ = true;
  }
  held_ &= pad.button;
  stick_held_ = stick_held_ && !centered;
  return {uint16_t(~held_), !stick_held_};
}

}  // namespace gatcha
