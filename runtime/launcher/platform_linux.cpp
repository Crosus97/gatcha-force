// SPDX-License-Identifier: GPL-3.0-or-later
#include "platform.hpp"

#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace platform {

void start() {}

bool path_too_long(const std::filesystem::path&) { return false; }
std::filesystem::path program_folder() { return std::filesystem::read_symlink("/proc/self/exe").parent_path(); }

// Como lo mira gettext.
bool spanish() {
  for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"})
    if (const char* v = std::getenv(name); v && *v)
      return std::strncmp(v, "es", 2) == 0 && !std::isalpha(static_cast<unsigned char>(v[2]));
  return false;
}

int screen_height() {
  int best = 0;
  std::error_code ec;
  for (std::filesystem::directory_iterator it("/sys/class/drm", ec), end; !ec && it != end; it.increment(ec)) {
    std::ifstream f(it->path() / "modes");  // vacío si no hay nada conectado; el primero es el preferido
    int w = 0, h = 0;
    if (std::string mode; std::getline(f, mode) && std::sscanf(mode.c_str(), "%dx%d", &w, &h) == 2)
      best = std::max(best, std::min(w, h));  // la de la Deck se anuncia girada, 800x1280
  }
  return best;
}

unsigned jobs_for_memory() { return 0; }

std::string quote(const std::string& s) {
  if (!s.empty() && s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-+=/.,@%") ==
                        std::string::npos)
    return s;
  std::string out = "'";
  for (const char c : s)
    out += c == '\'' ? std::string("'\\''") : std::string(1, c);
  return out + "'";
}

void set_default_env(const char* name, const std::string& value) { setenv(name, value.c_str(), 0); }

int run(const std::vector<std::string>& argv, const std::function<void(const std::string&)>& on_line,
        const std::filesystem::path& cwd) {
  int fds[2];
  if (pipe(fds) != 0)
    return -1;
  const pid_t pid = fork();
  if (pid < 0)
    return -1;
  if (pid == 0) {
    dup2(fds[1], STDOUT_FILENO);
    dup2(fds[1], STDERR_FILENO);
    close(fds[0]);
    close(fds[1]);
    if (!cwd.empty() && chdir(cwd.c_str()) != 0)
      _exit(127);
    std::vector<char*> args;
    for (const auto& a : argv)
      args.push_back(const_cast<char*>(a.c_str()));
    args.push_back(nullptr);
    execv(args[0], args.data());
    std::fprintf(stderr, platform::spanish() ? "no se pudo ejecutar %s: %s\n" : "could not run %s: %s\n", args[0], std::strerror(errno));
    _exit(127);
  }
  close(fds[1]);
  FILE* in = fdopen(fds[0], "r");
  std::string line;
  for (int c; (c = std::fgetc(in)) != EOF;) {
    if (c != '\n' && c != '\r') {
      line.push_back(char(c));
    } else if (!line.empty()) {
      on_line(line);
      line.clear();
    }
  }
  if (!line.empty())
    on_line(line);
  std::fclose(in);
  int status = 0;
  waitpid(pid, &status, 0);
  return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

int hand_over(const std::vector<std::string>& args, std::string& error) {
  std::vector<char*> argv;
  for (const auto& a : args)
    argv.push_back(const_cast<char*>(a.c_str()));
  argv.push_back(nullptr);
  execv(argv[0], argv.data());
  error = std::strerror(errno);
  return 127;
}

bool smart_app_control_on() { return false; }
bool library_blocked(const std::filesystem::path&) { return false; }
bool silent() { return false; }
void show_message(const std::string&) {}

}  // namespace platform
