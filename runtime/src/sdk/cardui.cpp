// Ventanas de la tarjeta de memoria (docs/MENU-AJUSTES.md, «Fase 1»). El módulo de la tarjeta del juego sigue decidiendo
// qué hacer; aquí se sustituyen sus tres funciones de pantalla. Los mensajes de que todo va bien ni salen ni esperan: queda
// el icono del juego, que lo dibuja aparte mientras lee o escribe. Los de error salen en una ventana nuestra (card_ui.cpp).
#include "sdk.hpp"

#include "../guest.hpp"

#include <algorithm>
#include <cstdio>

namespace gatcha {
namespace {

// Estado de la tarjeta, S (801AE92C-801AE97C y 801AF660-801AF6DC lo ponen a cero, 216 bytes).
constexpr uint32_t kState = 0x803D4978u;
constexpr uint32_t kStep = 1, kSubstep = 2, kTable = 3, kNoticeWait = 4, kStartWait = 6, kSlot = 152, kDone = 168, kResult = 172,
                   kPads = 192, kVariableText = 196, kMessage = 204, kFlags = 205, kPhase = 209, kBlink = 210, kCursor = 211;

// Mensajes de que todo va bien (docs/MENU-AJUSTES.md): comprobar, cargar, guardar, formatear y borrar.
constexpr bool quiet(int message) {
  return (message >= 0 && message <= 5) || message == 7 || message == 14 || message == 15 || message == 17 || message == 18;
}
constexpr int kSaved = 7, kSaveFailed = 8;
constexpr int kNoSave = 10;  // la tarjeta no tiene partida: no es un error, y se sigue sin preguntar
constexpr uint8_t kManageCard = 31;  // lleva al menú de la consola, que aquí no existe
constexpr uint8_t kReplaceCard = 30, kInsertCard = 41, kRetry = 42;
constexpr int kDeafFrames = 15;  // lo que tarda una ventana en admitir botones, para no cerrarla sin leerla

int frames_open = 0;  // de la ventana actual; solo desde el hilo del juego
int idle_frames = 0;

// Al guardar desde el menú de la historia, el mapa se queda oscuro hasta que se acaba. Lo decide +44 del objeto de la
// historia (801A746C-801A74BC): a 0, se aclara solo en 5 fotogramas. Los avisos oscurecen lo de detrás por su cuenta.
constexpr uint8_t kStorySave = 0x42;  // indicadores (801B0F80-801B0F98)
void clear_story_dim(Guest& g) {
  const uint32_t story = g.read32(g.cpu().gpr[13] - 21068u);
  if (g.read8(kState + kFlags) == kStorySave && story != 0)
    g.write32(story + 44, 0);
}

}  // namespace

namespace sdk {
namespace {

// 801B2080(tipo, colchón, puntero al mensaje): crea la ventana. Las de error y las que esperan se llevan S como ventana:
// quien llama solo lee de ella la altura (+332 y +340), y se la pasa a 801AF0F4, que aquí no la usa. El tipo 0, sin
// mensaje, es el rótulo LOAD o SAVE; quien lo crea no guarda el puntero.
void CardWindowCreate(Guest& g) {
  auto& c = g.cpu();
  const uint32_t text = c.gpr[5];
  clear_story_dim(g);
  c.gpr[3] = text ? kState : 0;
  if (!text)
    return;
  int message = int8_t(g.read8(text));
  if (message == kSaved) {
    // El juego ha escrito en la tarjeta: falta que haya llegado al fichero. Si no, se pasa a su «no se ha podido
    // guardar» (801B14CC-801B1500), que deja reintentar.
    if (g.card().pending() && g.card_idle())
      g.sync_card();
    if (g.card().failure() != MemoryCard::Failure::None) {
      message = kSaveFailed;
      g.write8(kState + kMessage, uint8_t(message));
      g.write8(kState + kStep, 4);
      g.write8(kState + kSubstep, 0);
      g.write8(kState + kTable, 3);
      g.write32(kState + kDone, 0);
    }
  }
  idle_frames = 0;
  frames_open = 0;
  if (quiet(message) || message == kNoSave) {
    g.card_ui.close();
    return;
  }
  const uint32_t slot = g.read32(kState + kSlot);
  const bool folder = slot == 0 && (g.card().failure() == MemoryCard::Failure::Write || !g.card().present());
  g.card_ui.open(message, slot, folder ? g.card().folder_text() : "");
  std::printf("[tarjeta] aviso %d\n", message);
  std::fflush(stdout);
}

// 801B27A0(ventana): ¿ya se ha abierto? Quien llama empieza entonces a descontar la espera (+4 o +6).
void CardWindowReady(Guest& g) {
  auto& c = g.cpu();
  if (c.gpr[3] != kState) {  // la pregunta del escaneo progresivo
    c.gpr[3] = g.read8(c.gpr[3] + 324) != 0;
    return;
  }
  if (quiet(int8_t(g.read8(kState + kMessage)))) {
    g.write16(kState + kNoticeWait, 1);
    g.write16(kState + kStartWait, 1);
  }
  c.gpr[3] = 1;
}

// 801AF0F4(S, opción, x, y, tabla, colores): la misma lógica, sin dibujar. Tabla en 8038096C, 8 bytes por entrada.
void CardWindowOptions(Guest& g) {
  auto& c = g.cpu();
  if (int8_t(g.read8(kState + kMessage)) == kNoSave) {
    c.gpr[3] = 0x80;  // opción 0, seguir sin cargar (801AFFF0-801B0020)
    return;
  }
  const uint32_t table = 0x8038096Cu + c.gpr[7] * 8;
  int option = int32_t(c.gpr[4]);
  const uint8_t flags = g.read8(table), on_cancel = g.read8(table + 2);
  const uint32_t texts = g.read32(table + 4);
  CardUi::Options shown;
  for (int i = 0; i < int8_t(g.read8(table + 1)) && shown.count < int(CardUi::kMaxOptions); ++i) {
    uint8_t n = g.read8(texts + uint32_t(i));
    if (n == 0xFF)
      n = g.read8(c.gpr[13] - 23500u + g.read32(kState + kVariableText));
    if (n == kManageCard)  // siempre es la última
      break;
    shown.text[size_t(shown.count++)] = n;
  }
  const auto sound = [&](uint32_t n) { g.call(0x800F0468u, {0, n, 0}); };
  const bool other = (g.read8(kState + kFlags) & 0x3F) != 0;  // fuera del arranque y de la historia suenan otros
  const uint8_t phase = g.read8(kState + kPhase);
  if (phase == 0 && ++frames_open > kDeafFrames) {
    g.write8(kState + kCursor, uint8_t(option));
    const uint32_t pads = flags & 2 ? 15 : g.read32(kState + kPads);
    const uint32_t direction = g.call(0x8008BAB0u, {pads, 3, 1});
    const uint32_t stop = (flags >> 2 & 1) ^ 1;  // al llegar al final: parar, o dar la vuelta
    const int moved = int32_t(
        g.call(flags & 1 ? 0x8008BA58u : 0x8008BA00u, {direction, uint32_t(option), uint32_t(shown.count - 1), stop}));
    if (moved != option) {
      sound(other ? 119 : 1);
      g.write8(kState + kCursor, uint8_t(moved));
    }
    if (g.call(0x8008B908u, {pads}) != 0) {
      g.write8(kState + kPhase, 1);
      g.write8(kState + kCursor, on_cancel | 0x80);
      sound(other ? 123 : 3);
    } else if (g.call(0x8008B810u, {pads}) != 0) {
      g.write8(kState + kPhase, 1);
      g.write8(kState + kCursor, g.read8(kState + kCursor) | 0x80);
      sound(other ? 122 : 2);
    }
    g.write8(kState + kBlink, 10);  // fotogramas con la elegida marcada; el juego espera 60
    option = g.read8(kState + kCursor) & 0x7F;
  } else if (phase == 1) {
    const int left = int8_t(g.read8(kState + kBlink)) - 1;
    g.write8(kState + kBlink, uint8_t(std::max(left, 0)));
    if (left < 0)
      g.write8(kState + kPhase, 2);
  } else if (phase == 2) {
    option = int8_t(g.read8(kState + kCursor));
  }
  const int chosen = option & 0x7F;
  shown.cursor = chosen;
  shown.chosen = g.read8(kState + kPhase) != 0;
  g.card_ui.options(shown);
  if (option & 0x80) {  // decidido: el juego sigue y, si hace falta, crea otra
    g.card_ui.close();
    const uint8_t n = chosen < shown.count ? shown.text[size_t(chosen)] : 0;
    if ((n == kReplaceCard || n == kInsertCard || n == kRetry) && !g.card().present())
      g.reopen_card();
  }
  c.gpr[3] = uint32_t(option);
}

constexpr Native kNatives[] = {
    {"CardWindowCreate", &CardWindowCreate},
    {"CardWindowReady", &CardWindowReady},
    {"CardWindowOptions", &CardWindowOptions},
};

}  // namespace

std::span<const Native> cardui_natives() { return kNatives; }

}  // namespace sdk

// Una vez por fotograma: el módulo no avisa cuando acaba. Trabajando, +1 nunca se queda a 0; al acabar queda a 0
// (arranque) o deja un resultado.
void Guest::watch_card_ui() {
  const bool working = read8(kState + kStep) != 0 && read32(kState + kResult) == 0;
  idle_frames = working ? 0 : idle_frames + 1;
  if (idle_frames == 3)
    card_ui.close();
}

void Guest::reopen_card() {
  std::string error;
  if (card_.reopen(error))
    std::printf("[tarjeta] ranura A otra vez: %zu partidas\n", card_.files());
  else
    std::printf("[tarjeta] sigue sin poder usarse: %s\n", error.c_str());
  for (const std::string& line : card_.log())
    std::printf("[tarjeta] %s\n", line.c_str());
  card_.clear_log();
  std::fflush(stdout);
}

void Guest::trace_card() {
  struct Now {
    uint32_t phase, window, result, option, message, slot;
    bool operator==(const Now&) const = default;
  };
  static Now last{};
  static uint64_t since = 0;
  const Now now{read32(kState), read32(kState + 180), read32(kState + kResult), read32(kState + 208),
                read16(kState + kMessage), read32(kState + kSlot)};
  if (now == last)
    return;
  std::printf("[traza] lectura %llu (+%llu): fase %08X espera %d/%d resultado %d ventana %08X mensaje %d ind %02X ranura %u "
              "opción %08X\n",
              static_cast<unsigned long long>(pad_reads_), static_cast<unsigned long long>(pad_reads_ - since), now.phase,
              int16_t(read16(kState + kNoticeWait)), int16_t(read16(kState + kStartWait)), int32_t(now.result), now.window,
              int8_t(now.message >> 8), now.message & 0xFF, now.slot, now.option);
  std::fflush(stdout);
  last = now;
  since = pad_reads_;
}

}  // namespace gatcha
