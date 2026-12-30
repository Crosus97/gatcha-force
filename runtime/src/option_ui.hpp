// OPTION del juego, sustituido por nuestro menú (docs/MENU-AJUSTES.md, «Fase 2»). El hilo del juego hace lo que el menú
// pide (sdk/option.cpp); el principal lo dibuja y lee el mando (menu.cpp).
#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

namespace gatcha {

// Los ajustes de sonido y vibración que se están usando.
struct GameOptions {
  static constexpr int kMaxVolume = 100;
  bool mono = false;
  std::array<uint8_t, 3> volume{kMaxVolume, kMaxVolume, kMaxVolume};  // música, efectos y voces, de 0 a 100
  uint8_t rumble = 0;                                                  // un bit por jugador
  bool operator==(const GameOptions&) const = default;
};

// Los elegidos en nuestro menú (ajustes.ini). Mandan sobre los de la partida; lo que falta lo pone ella.
struct GameChoices {
  std::optional<bool> mono;
  std::array<std::optional<uint8_t>, 3> volume;
  std::array<std::optional<bool>, 4> rumble;

  GameOptions over(GameOptions o) const {
    o.mono = mono.value_or(o.mono);
    for (size_t i = 0; i < volume.size(); ++i)
      o.volume[i] = volume[i].value_or(o.volume[i]);
    for (size_t p = 0; p < rumble.size(); ++p)
      if (rumble[p])
        o.rumble = uint8_t(*rumble[p] ? o.rumble | 1u << p : o.rumble & ~(1u << p));
    return o;
  }
  // Lo que ha cambiado de `from` a `to` pasa a estar elegido.
  void choose(const GameOptions& from, const GameOptions& to) {
    if (from.mono != to.mono)
      mono = to.mono;
    for (size_t i = 0; i < volume.size(); ++i)
      if (from.volume[i] != to.volume[i])
        volume[i] = to.volume[i];
    for (size_t p = 0; p < rumble.size(); ++p)
      if ((from.rumble ^ to.rumble) >> p & 1)
        rumble[p] = (to.rumble >> p & 1) != 0;
  }
  static GameChoices all(const GameOptions& o) {
    GameChoices c;
    c.mono = o.mono;
    for (size_t i = 0; i < c.volume.size(); ++i)
      c.volume[i] = o.volume[i];
    for (size_t p = 0; p < c.rumble.size(); ++p)
      c.rumble[p] = (o.rumble >> p & 1) != 0;
    return c;
  }
};

class OptionUi {
public:
  enum class Sound : uint8_t { Move, Accept, Back };
  struct Requests {
    std::vector<Sound> sounds;
    bool reset = false, credits = false, leave = false;
  };

  // ---- Hilo del juego ----
  // Una vez por fotograma en OPTION. Devuelve lo pedido desde la vez anterior.
  Requests take() {
    std::lock_guard lock(mutex_);
    return std::exchange(requests_, {});
  }
  // `active`: la tele es nuestra. En los créditos, no.
  void show(bool active) {
    std::lock_guard lock(mutex_);
    active_ = active && !requests_.leave && !requests_.credits;
  }
  // Una vez por fotograma, en cualquier sitio: con lo que tiene puesto el juego, lo que tiene que tener.
  GameOptions wanted(const GameOptions& now) {
    std::lock_guard lock(mutex_);
    return options_ = choices_.over(now);
  }

  // ---- Hilo principal ----
  bool active() {
    std::lock_guard lock(mutex_);
    return active_;
  }
  GameOptions options() {
    std::lock_guard lock(mutex_);
    return options_;
  }
  void choose(const GameChoices& choices) {
    std::lock_guard lock(mutex_);
    choices_ = choices;
  }
  void change(const GameOptions& options) {
    std::lock_guard lock(mutex_);
    choices_.choose(options_, options);
    options_ = options;
  }
  void play(Sound sound) {
    std::lock_guard lock(mutex_);
    if (active_)
      requests_.sounds.push_back(sound);
  }
  // Todo como venía, también los botones que guarda el juego.
  void reset() {
    std::lock_guard lock(mutex_);
    requests_.reset = true;
    options_ = {};
    choices_ = GameChoices::all(options_);
  }
  void credits() {
    std::lock_guard lock(mutex_);
    requests_.credits = true;
    active_ = false;
  }
  void leave() {
    std::lock_guard lock(mutex_);
    requests_.leave = true;
    active_ = false;
  }

private:
  std::mutex mutex_;
  bool active_ = false;
  GameOptions options_;
  GameChoices choices_;
  Requests requests_;
};

}  // namespace gatcha
