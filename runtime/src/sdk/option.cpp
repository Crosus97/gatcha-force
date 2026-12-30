// OPTION (docs/MENU-AJUSTES.md, «Fase 2»). El juego lleva la cámara a la tele, carga y guarda la partida como siempre;
// aquí se sustituye su menú (800FF618) por el nuestro, que está en el hilo principal.
#include "sdk.hpp"

#include "../guest.hpp"

#include <bit>
#include <cstdio>

namespace gatcha::sdk {
namespace {

// Estado de OPTION, puntero en r13-31852.
constexpr uint32_t kPhase = 0, kSubphase = 1, kStep = 2, kWait = 8, kObject = 6200;
// Del objeto que dibuja el menú original: acabado, visible, fila y lista.
constexpr uint32_t kFinished = 36, kVisible = 40, kRow = 21, kList = 44;
// Ajustes, puntero en r13-31828.
constexpr uint32_t kMono = 43, kLevels = 44, kRumble = 48;

uint32_t state(Guest& g) { return g.read32(g.cpu().gpr[13] - 31852u); }
uint32_t settings(Guest& g) { return g.read32(g.cpu().gpr[13] - 31828u); }

GameOptions read_options(Guest& g) {
  const uint32_t s = settings(g);
  GameOptions o;
  o.mono = g.read8(s + kMono) != 0;
  for (uint32_t i = 0; i < o.level.size(); ++i)
    o.level[i] = g.read8(s + kLevels + i);
  o.rumble = g.read8(s + kRumble) & 15;
  return o;
}

// Lo mismo que hace el juego con cada fila (800FF818-800FF900).
void apply(Guest& g, const GameOptions& want) {
  const GameOptions now = read_options(g);
  const uint32_t s = settings(g);
  if (want.mono != now.mono) {
    g.write8(s + kMono, want.mono);
    g.call(0x802057D0u, {!want.mono});  // OSSetSoundMode
    g.call(0x800F0F38u, {!want.mono});
    g.call(0x8026E0E0u, {want.mono});
  }
  for (uint32_t i = 0; i < want.level.size(); ++i)
    g.write8(s + kLevels + i, want.level[i]);
  if (want.level[0] != now.level[0]) {  // la música que suena; efectos y voces lo miran al empezar cada sonido
    auto& c = g.cpu();
    c.fpr[1] = c.ps1[1] = std::bit_cast<float>(g.read32(c.gpr[2] - 22336u));
    g.call(0x800E9C78u, {2});
  }
  for (uint32_t p = 0; p < 4; ++p) {
    const bool on = want.rumble >> p & 1;
    if (on == bool(now.rumble >> p & 1))
      continue;
    const uint8_t bits = g.read8(s + kRumble);
    g.write8(s + kRumble, uint8_t(on ? bits | 1u << p : bits & ~(1u << p)));
    g.write8(s + p * 8 + 7, on);
    if (on)
      g.call(0x8010D880u, {p, 5});  // una muestra
  }
}

void play(Guest& g, OptionUi::Sound sound) {
  switch (sound) {
  case OptionUi::Sound::Move: g.call(0x800F03C0u, {0, 119}); break;
  case OptionUi::Sound::Accept: g.call(0x800F0468u, {0, 122, 0}); break;
  case OptionUi::Sound::Back: g.call(0x800F0468u, {0, 123, 0}); break;
  }
}

void set_phase(Guest& g, uint8_t phase) {
  g.write8(state(g) + kPhase, phase);
  std::printf("[opciones] fase %u\n", phase);
  std::fflush(stdout);
}

// 800FF618(): un fotograma de OPTION. Devuelve si ha terminado.
void OptionStep(Guest& g) {
  const uint32_t s = state(g), object = s + kObject;
  switch (g.read8(s + kPhase)) {
  case 0:  // 800FF664, con el menú original sin enseñar
    g.write8(s + kSubphase, 0);
    g.write8(object + kRow, 0);
    g.write32(object + kFinished, 0);
    g.write32(object + kVisible, 0);
    g.write32(object + kList, 0);
    g.option_ui.take();
    g.option_ui.show(true, read_options(g));
    set_phase(g, 1);
    break;
  case 1: {
    if (g.read8(s + kSubphase) == 1) {  // créditos
      if (g.call(0x800FFABCu, {object}) == 0) {
        g.write8(s + kSubphase, 0);
        g.write16(s + kWait, 0);
        g.write32(object + kVisible, 0);
        g.write32(object + kList, 0);
        g.option_ui.show(true, read_options(g));
      }
      break;
    }
    const OptionUi::Requests r = g.option_ui.take();
    for (const auto sound : r.sounds)
      play(g, sound);
    if (r.reset) {
      g.write8(s + kStep, 0);
      g.write16(s + kWait, 0);
      g.call(0x800FFA1Cu);
      apply(g, {});
    }
    if (r.options)
      apply(g, *r.options);
    if (r.credits) {
      g.write32(object + kVisible, 1);
      g.write8(s + kSubphase, 1);
      g.write8(s + kStep, 0);
      g.write16(s + kWait, 1);
    }
    if (r.leave)
      set_phase(g, 2);
    g.option_ui.show(!r.leave && !r.credits, read_options(g));
    break;
  }
  default:  // 800FFA04
    g.write32(object + kFinished, 1);
    g.write32(object + kVisible, 0);
    g.write32(object + kList, 0);
  }
  g.cpu().gpr[3] = g.read32(object + kFinished);
}

constexpr Native kNatives[] = {{"OptionStep", &OptionStep}};

}  // namespace

std::span<const Native> option_natives() { return kNatives; }

}  // namespace gatcha::sdk
