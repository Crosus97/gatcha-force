#include "sdk.hpp"

#include "../guest.hpp"

#include <cstdio>
#include <cstring>

namespace gatcha::sdk {
namespace {

struct VaArgs {
  Guest& g;
  int gpr;        // siguiente r (3..10)
  int fpr = 1;    // siguiente f (1..8)
  bool fp_in_regs;
  uint32_t overflow;  // zona de parámetros del llamante

  uint32_t next32() {
    if (gpr <= 10)
      return g.cpu().gpr[gpr++];
    const uint32_t v = g.read32(overflow);
    overflow += 4;
    return v;
  }
  uint64_t next64() {
    // Un long long va en un par impar-par (r3:r4, r5:r6…) o, en la pila, alineado a 8.
    if (gpr <= 9) {
      if ((gpr & 1) == 0)
        ++gpr;
      const uint64_t hi = g.cpu().gpr[gpr], lo = g.cpu().gpr[gpr + 1];
      gpr += 2;
      return (hi << 32) | lo;
    }
    gpr = 11;
    overflow = (overflow + 7u) & ~7u;
    const uint64_t hi = g.read32(overflow), lo = g.read32(overflow + 4);
    overflow += 8;
    return (hi << 32) | lo;
  }
  double next_double() {
    if (fp_in_regs && fpr <= 8)
      return g.cpu().fpr[fpr++];
    fpr = 9;
    overflow = (overflow + 7u) & ~7u;
    const uint64_t bits = (uint64_t(g.read32(overflow)) << 32) | g.read32(overflow + 4);
    overflow += 8;
    double d;
    std::memcpy(&d, &bits, 8);
    return d;
  }
};

}  // namespace

std::string format_guest(Guest& g, const std::string& fmt, int first_gpr) {
  VaArgs va{g, first_gpr, 1, (g.cpu().cr & (0x80000000u >> 6)) != 0, g.cpu().gpr[1] + 8u};
  std::string out;
  for (size_t i = 0; i < fmt.size(); ++i) {
    if (fmt[i] != '%') {
      out.push_back(fmt[i]);
      continue;
    }
    // %[flags][ancho][.precisión][longitud]conversión
    size_t j = i + 1;
    std::string spec = "%";
    while (j < fmt.size() && std::strchr("-+ #0", fmt[j]))
      spec.push_back(fmt[j++]);
    auto number = [&] {
      if (j < fmt.size() && fmt[j] == '*') {
        spec += std::to_string(int32_t(va.next32()));
        ++j;
        return;
      }
      while (j < fmt.size() && fmt[j] >= '0' && fmt[j] <= '9')
        spec.push_back(fmt[j++]);
    };
    number();
    if (j < fmt.size() && fmt[j] == '.') {
      spec.push_back(fmt[j++]);
      number();
    }
    int longs = 0;
    bool half = false;
    while (j < fmt.size() && std::strchr("hlLqjzt", fmt[j])) {
      if (fmt[j] == 'l' || fmt[j] == 'q' || fmt[j] == 'L')
        ++longs;
      if (fmt[j] == 'h')
        half = true;
      ++j;
    }
    if (j >= fmt.size())
      break;
    const char c = fmt[j];
    char buf[512];
    switch (c) {
    case '%':
      out.push_back('%');
      break;
    case 'd':
    case 'i':
      if (longs >= 2)
        std::snprintf(buf, sizeof buf, (spec + "lld").c_str(), (long long)int64_t(va.next64()));
      else
        std::snprintf(buf, sizeof buf, (spec + "d").c_str(),
                      half ? int(int16_t(va.next32())) : int(int32_t(va.next32())));
      out += buf;
      break;
    case 'u':
    case 'x':
    case 'X':
    case 'o':
      if (longs >= 2)
        std::snprintf(buf, sizeof buf, (spec + "ll" + c).c_str(), (unsigned long long)va.next64());
      else
        std::snprintf(buf, sizeof buf, (spec + c).c_str(),
                      half ? unsigned(uint16_t(va.next32())) : unsigned(va.next32()));
      out += buf;
      break;
    case 'p':
      std::snprintf(buf, sizeof buf, "0x%08x", unsigned(va.next32()));
      out += buf;
      break;
    case 'c':
      std::snprintf(buf, sizeof buf, (spec + "c").c_str(), int(uint8_t(va.next32())));
      out += buf;
      break;
    case 's': {
      const uint32_t p = va.next32();
      const std::string str = p ? g.read_cstr(p) : std::string("(null)");
      std::snprintf(buf, sizeof buf, (spec + "s").c_str(), str.c_str());
      out += buf;
      break;
    }
    case 'f':
    case 'F':
    case 'e':
    case 'E':
    case 'g':
    case 'G':
    case 'a':
    case 'A':
      std::snprintf(buf, sizeof buf, (spec + c).c_str(), va.next_double());
      out += buf;
      break;
    case 'n':
      va.next32();  // no se escribe nada en la memoria del juego
      break;
    default:
      out += spec;
      out.push_back(c);
      break;
    }
    i = j;
  }
  return out;
}

}  // namespace gatcha::sdk
