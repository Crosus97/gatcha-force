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

// Los ajustes que guarda el propio juego en la partida.
struct GameOptions {
  static constexpr int kMaxLevel = 4;
  bool mono = false;
  std::array<uint8_t, 3> level{kMaxLevel, kMaxLevel, kMaxLevel};  // música, efectos y voces
  uint8_t rumble = 0;                                              // un bit por jugador
  bool operator==(const GameOptions&) const = default;
};

class OptionUi {
public:
  enum class Sound : uint8_t { Move, Accept, Back };
  struct Requests {
    std::optional<GameOptions> options;
    std::vector<Sound> sounds;
    bool reset = false, credits = false, leave = false;
  };

  // ---- Hilo del juego ----
  // Una vez por fotograma en OPTION. Devuelve lo pedido desde la vez anterior.
  Requests take() {
    std::lock_guard lock(mutex_);
    return std::exchange(requests_, {});
  }
  // `active`: la tele es nuestra. En los créditos, no. Si mientras tanto se ha pedido algo, manda lo pedido.
  void show(bool active, const GameOptions& now) {
    std::lock_guard lock(mutex_);
    active_ = active && !requests_.leave && !requests_.credits;
    if (!requests_.options && !requests_.reset)
      options_ = now;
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
  void change(const GameOptions& options) {
    std::lock_guard lock(mutex_);
    requests_.options = options_ = options;
  }
  void play(Sound sound) {
    std::lock_guard lock(mutex_);
    if (active_)
      requests_.sounds.push_back(sound);
  }
  // Todo como venía, también los botones que guarda el juego.
  void reset() {
    std::lock_guard lock(mutex_);
    requests_.options.reset();
    requests_.reset = true;
    options_ = {};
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
  Requests requests_;
};

}  // namespace gatcha
