// Todas las sustituciones nativas, por subsistema.
#include "sdk.hpp"

#include <vector>

namespace gatcha::sdk {

std::span<const Native> os_natives();
std::span<const Native> exi_natives();
std::span<const Native> si_natives();
std::span<const Native> alarm_natives();
std::span<const Native> dvd_natives();
std::span<const Native> context_natives();
std::span<const Native> gx_natives();
std::span<const Native> vi_natives();
std::span<const Native> audio_natives();
std::span<const Native> pad_natives();
std::span<const Native> card_natives();
std::span<const Native> cardui_natives();
std::span<const Native> option_natives();

std::span<const Native> natives() {
  static const std::vector<Native> all = [] {
    std::vector<Native> v;
    for (auto part : {os_natives(), exi_natives(), si_natives(), alarm_natives(), dvd_natives(), context_natives(), gx_natives(), vi_natives(), audio_natives(), pad_natives(), card_natives(), cardui_natives(), option_natives()})
      v.insert(v.end(), part.begin(), part.end());
    return v;
  }();
  return all;
}

std::span<const Registers> os_registers();
std::span<const Registers> vi_registers();
std::span<const Registers> audio_registers();

const Registers* find_registers(uint32_t pc, uint32_t address) {
  for (auto part : {os_registers(), vi_registers(), audio_registers()})
    for (const Registers& r : part)
      if (pc >= r.code_first && pc <= r.code_last && address >= r.first && address <= r.last)
        return &r;
  return nullptr;
}

}  // namespace gatcha::sdk
