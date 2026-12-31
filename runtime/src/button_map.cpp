#include "button_map.hpp"

#include <utility>

namespace gatcha {

void ButtonMap::compact(int action) {
  auto& s = slot[size_t(action)];
  if (s[0] == 0)
    std::swap(s[0], s[1]);
}

ButtonMap::Result ButtonMap::assign(int action, int s, ButtonCode code, int& other) {
  ButtonCode& mine = slot[size_t(action)][size_t(s)];
  Result result = Result::Done;
  other = action;
  for (int a = 0; a < kPadActions; ++a)
    for (int i = 0; i < kSlots; ++i) {
      ButtonCode& theirs = slot[size_t(a)][size_t(i)];
      if (theirs != code || &theirs == &mine)
        continue;
      if (a != action) {
        other = a;
        if (mine == 0 && slot[size_t(a)][size_t(1 - i)] == 0)
          return Result::Taken;
        result = mine != 0 ? Result::Swapped : Result::Done;
      }
      theirs = std::exchange(mine, 0);
      compact(a);
      if (a == action) {  // al compactar puede haber cambiado de sitio: los dos son suyos
        auto& own = slot[size_t(a)];
        const ButtonCode rest = own[0] != 0 ? own[0] : own[1];
        own = s == 0 ? std::array{code, rest} : std::array{rest, code};
        compact(a);
        return Result::Done;
      }
    }
  mine = code;
  compact(action);
  return result;
}

bool ButtonMap::clear(int action, int s) {
  auto& own = slot[size_t(action)];
  if (own[size_t(s)] == 0)
    return true;
  if (own[size_t(1 - s)] == 0)
    return false;
  own[size_t(s)] = 0;
  compact(action);
  return true;
}

}  // namespace gatcha
