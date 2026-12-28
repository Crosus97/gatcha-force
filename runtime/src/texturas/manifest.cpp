#include "texturas/manifest.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>

namespace gatcha::hd {

PackInfo read_pack(const std::filesystem::path& folder, uint64_t disc_id) {
  PackInfo info;
  std::ifstream f(folder / "manifiesto.txt");
  std::string line, word;
  if (!f || !std::getline(f, line))
    return info;
  std::istringstream head(line);
  if (!(head >> word) || word != "gatcha-texturas-hd")
    return info;
  char id[24];
  std::snprintf(id, sizeof id, "disco=%016llx", (unsigned long long)disc_id);
  while (head >> word) {
    if (word == id)
      info.found = true;
    else if (word == "receta=" + std::to_string(kRecipe))
      info.current = true;
    else if (word == "modelo=pbrify")
      info.pbrify = true;
    else if (word == "escala=2" || word == "escala=4")
      info.scale = unsigned(word.back() - '0');
  }
  if (!info.found || info.scale == 0)
    return {};
  while (std::getline(f, line)) {
    if (line.starts_with("tex1_"))
      ++info.done;
    else if (line.starts_with("fin "))
      info.complete = true;
  }
  return info;
}

}  // namespace gatcha::hd
