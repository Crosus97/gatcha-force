// OPTION (docs/MENU-AJUSTES.md, «Fase 2»). El juego lleva la cámara a la tele, carga y guarda la partida como siempre;
// aquí se sustituye su menú (800FF618) por el nuestro, que está en el hilo principal. El sonido y la vibración se aplican en
// cualquier sitio, una vez por fotograma (Guest::apply_options).
#include "sdk.hpp"

#include "../guest.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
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

// El volumen del juego: 5 niveles que eligen un factor de una tabla en la RAM, de 0,6 a 1. Para tener de 0 a 100, los cinco de
// cada tabla se cambian por el nuestro. La música y las voces van por tres canales de 68 bytes, con una tabla cada uno:
// 0 y 1, voces; 2, música (800E9970). Los efectos tienen la suya, que miran al empezar cada sonido (800EFB3C).
constexpr uint32_t kStreamGains = 0x80319FFCu, kEffectGains = 0x8031B430u, kStreams = 0x803CD218u;
constexpr uint32_t kGains = 5, kStreamSize = 68, kStreamCount = 3;
// Del canal: en marcha, volumen de ahora (de 0 a 127), los dos topes y lo que cambia por fotograma en un fundido.
constexpr uint32_t kPlaying = 0, kVolume = 12, kHigh = 16, kLow = 20, kFade = 28;
// En vez de cero, para poder volver a subir lo que ya está sonando: a 127 da menos de 1, que es silencio.
constexpr float kSilence = 1e-4f;
enum { kMusic, kEffects, kVoices };

float read_float(Guest& g, uint32_t a) { return std::bit_cast<float>(g.read32(a)); }
void write_float(Guest& g, uint32_t a, float v) { g.write32(a, std::bit_cast<uint32_t>(v)); }

uint32_t gains(uint32_t kind) { return kind == kEffects ? kEffectGains : kStreamGains + (kind == kMusic ? 2 : 0) * kGains * 4; }
float gain(Guest& g, uint32_t kind) {
  const uint32_t level = std::min<uint32_t>(g.read8(settings(g) + kLevels + kind), kGains - 1);
  return read_float(g, gains(kind) + level * 4);
}
uint8_t percent(float v) { return uint8_t(std::clamp(int(std::lround(v * 100)), 0, GameOptions::kMaxVolume)); }

void set_volume(Guest& g, uint32_t kind, uint8_t want) {
  const float before = gain(g, kind), now = std::max(float(want) / 100, kSilence);
  const auto fill = [&](uint32_t table) {
    for (uint32_t i = 0; i < kGains; ++i)
      write_float(g, table + i * 4, now);
  };
  if (kind == kEffects) {
    fill(kEffectGains);
    return;
  }
  for (uint32_t n = kind == kMusic ? 2 : 0; n < (kind == kMusic ? kStreamCount : 2); ++n) {
    fill(kStreamGains + n * kGains * 4);
    // Lo que ya suena, y su fundido si lo hay, en la misma proporción.
    const uint32_t stream = kStreams + n * kStreamSize;
    if (g.read8(stream + kPlaying) == 0 || before <= 0)
      continue;
    for (const uint32_t field : {kVolume, kHigh, kLow, kFade})
      write_float(g, stream + field, read_float(g, stream + field) * (now / before));
    auto& c = g.cpu();
    c.fpr[1] = c.ps1[1] = read_float(g, stream + kVolume);
    g.call(0x800E95A4u, {n});
  }
}

GameOptions read_options(Guest& g) {
  const uint32_t s = settings(g);
  GameOptions o;
  o.mono = g.read8(s + kMono) != 0;
  for (uint32_t i = 0; i < o.volume.size(); ++i)
    o.volume[i] = percent(gain(g, i));
  o.rumble = g.read8(s + kRumble) & 15;
  return o;
}

// Estéreo y vibración, lo mismo que hace el juego con sus filas (800FF818-800FF900).
void apply(Guest& g, const GameOptions& now, const GameOptions& want, bool sample) {
  const uint32_t s = settings(g);
  if (want.mono != now.mono) {
    g.write8(s + kMono, want.mono);
    g.call(0x802057D0u, {!want.mono});  // OSSetSoundMode
    g.call(0x800F0F38u, {!want.mono});
    g.call(0x8026E0E0u, {want.mono});
  }
  for (uint32_t i = 0; i < want.volume.size(); ++i)
    if (want.volume[i] != now.volume[i])
      set_volume(g, i, want.volume[i]);
  for (uint32_t p = 0; p < 4; ++p) {
    const bool on = want.rumble >> p & 1;
    if (on == bool(now.rumble >> p & 1))
      continue;
    const uint8_t bits = g.read8(s + kRumble);
    g.write8(s + kRumble, uint8_t(on ? bits | 1u << p : bits & ~(1u << p)));
    g.write8(s + p * 8 + 7, on);
    if (on && sample)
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
    g.option_ui.show(true);
    set_phase(g, 1);
    break;
  case 1: {
    if (g.read8(s + kSubphase) == 1) {  // créditos
      if (g.call(0x800FFABCu, {object}) == 0) {
        g.write8(s + kSubphase, 0);
        g.write16(s + kWait, 0);
        g.write32(object + kVisible, 0);
        g.write32(object + kList, 0);
        g.option_ui.show(true);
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
    }
    if (r.credits) {
      g.write32(object + kVisible, 1);
      g.write8(s + kSubphase, 1);
      g.write8(s + kStep, 0);
      g.write16(s + kWait, 1);
    }
    if (r.leave)
      set_phase(g, 2);
    g.option_ui.show(!r.leave && !r.credits);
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

// Lo elegido en nuestro menú manda sobre la partida, también después de cargarla. La muestra de vibración, solo en OPTION.
void gatcha::Guest::apply_options() {
  if (sdk::settings(*this) == 0)
    return;
  const GameOptions now = sdk::read_options(*this), want = option_ui.wanted(now);
  if (want == now)
    return;
  sdk::apply(*this, now, want, option_ui.active());
  std::printf("[opciones] %s, música %u, efectos %u, voces %u, vibración %X\n", want.mono ? "mono" : "estéreo", want.volume[0],
              want.volume[1], want.volume[2], want.rumble);
  std::fflush(stdout);
}
