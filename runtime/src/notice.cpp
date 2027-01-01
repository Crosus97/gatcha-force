#include "notice.hpp"

#include "gatcha_version.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <iterator>
#include <vector>

namespace gatcha {
namespace {

constexpr char kWhere[] = "(Player Reports → Write a Report)";  // en inglés en todos los idiomas: así sale en RecompLauncher
constexpr float kFontPixels = 44;
constexpr auto kGrace = std::chrono::milliseconds(400);  // lo que ya estuviera pulsado al abrir no cuenta

struct Language {
  const char* code;
  WORD id;                  // PRIMARYLANGID
  const char* state;        // {where} se cambia por kWhere
  const char* logs;
  const char* unknown;      // en vez de la ruta, si no se sabe cuál es
  const char* any;
  const wchar_t* fonts[3];  // en la carpeta de fuentes de Windows; vacío, Droid Sans
};

// Ninguna traducción da por hecho el género de quien escribe ni el de quien lee. El español y el inglés parten del texto del autor del proyecto. TRADUCCIONES SIN REVISAR por una persona nativa, escritas por
// Claude: japonés, francés, alemán, italiano, portugués de Brasil, chino simplificado, coreano y ruso. En español e inglés,
// también son suyas las líneas de los registros y del botón.
constexpr Language kLanguages[] = {
    {"en", LANG_ENGLISH,
     "The Windows version of Gatcha Force is still in development. If you find any bug, I'd really appreciate it if "
     "you reported it from RecompLauncher, on the game's page {where}. Thanks for testing it!",
     "Please attach the logs to your report. There is one folder per session, named by date and time, in:",
     "the logs folder inside the Gatcha Force folder",
     "Press any button or key to continue", {}},
    {"es", LANG_SPANISH,
     "La versión de Windows de Gatcha Force está en desarrollo. Si encuentras cualquier fallo, te agradecería mucho "
     "que lo reportaras desde RecompLauncher, en la página del juego {where}. ¡Gracias por probarla!",
     "Adjunta los registros al informe. Hay una carpeta por sesión, con la fecha y la hora, en:",
     "la carpeta logs dentro de la carpeta de Gatcha Force",
     "Pulsa cualquier botón o tecla para continuar", {}},
    {"ja", LANG_JAPANESE,  // sin revisar
     "Gatcha Force の Windows 版は現在開発中です。不具合を見つけた場合は、RecompLauncher のゲームページ {where} "
     "から報告していただけると大変助かります。お試しいただき、ありがとうございます！",
     "報告にはログを添付してください。ログは起動ごとに日時の名前のフォルダーに分かれ、次の場所にあります：",
     "Gatcha Force のフォルダー内の logs フォルダー",
     "いずれかのボタンまたはキーを押すと続行します", {L"YuGothM.ttc", L"meiryo.ttc", L"msgothic.ttc"}},
    {"fr", LANG_FRENCH,  // sin revisar
     "La version Windows de Gatcha Force est en cours de développement. Si vous trouvez un bug, cela m'aiderait "
     "beaucoup de le signaler depuis RecompLauncher, sur la page du jeu {where}. Merci de la tester !",
     "Joignez les journaux à votre rapport. Il y a un dossier par session, avec la date et l'heure, dans :",
     "le dossier logs, dans le dossier de Gatcha Force",
     "Appuyez sur un bouton ou une touche pour continuer", {}},
    {"de", LANG_GERMAN,  // sin revisar
     "Die Windows-Version von Gatcha Force befindet sich noch in der Entwicklung. Wenn du einen Fehler findest, würde "
     "ich mich sehr freuen, wenn du ihn in RecompLauncher auf der Seite des Spiels meldest {where}. Danke fürs Testen!",
     "Bitte füge deiner Meldung die Protokolle bei. Pro Sitzung gibt es einen Ordner mit Datum und Uhrzeit, und zwar "
     "hier:",
     "im Ordner logs im Ordner von Gatcha Force",
     "Beliebige Taste drücken, um fortzufahren", {}},
    {"it", LANG_ITALIAN,  // sin revisar
     "La versione Windows di Gatcha Force è ancora in sviluppo. Se trovi un bug, apprezzerei molto se lo segnalassi "
     "da RecompLauncher, nella pagina del gioco {where}. Grazie per averla provata!",
     "Allega i log alla segnalazione. C'è una cartella per sessione, con data e ora, in:",
     "la cartella logs nella cartella di Gatcha Force",
     "Premi un pulsante o un tasto qualsiasi per continuare", {}},
    {"pt", LANG_PORTUGUESE,  // de Brasil, sin revisar
     "A versão de Windows do Gatcha Force ainda está em desenvolvimento. Se você encontrar algum erro, eu agradeceria "
     "muito se o relatasse pelo RecompLauncher, na página do jogo {where}. Agradeço por testar!",
     "Anexe os registros ao seu relato. Há uma pasta por sessão, com a data e a hora, em:",
     "a pasta logs dentro da pasta do Gatcha Force",
     "Pressione qualquer botão ou tecla para continuar", {}},
    {"zh", LANG_CHINESE,  // simplificado, sin revisar
     "Gatcha Force 的 Windows 版本仍在开发中。如果您发现任何问题，恳请您在 RecompLauncher 的游戏页面 {where} 反馈，非常感谢。感谢您的试用！",
     "反馈时请附上日志文件。每次运行都有一个以日期和时间命名的文件夹，位于：",
     "Gatcha Force 文件夹中的 logs 文件夹",
     "按任意按钮或按键继续", {L"msyh.ttc", L"simsun.ttc", nullptr}},
    {"ko", LANG_KOREAN,  // sin revisar
     "Gatcha Force의 Windows 버전은 아직 개발 중입니다. 버그를 발견하시면 RecompLauncher의 게임 페이지 {where}에서 제보해 주시면 정말 감사하겠습니다. 테스트해 주셔서 "
     "감사합니다!",
     "제보하실 때 로그를 첨부해 주세요. 실행할 때마다 날짜와 시간으로 된 폴더가 생기며, 위치는 다음과 같습니다:",
     "Gatcha Force 폴더 안의 logs 폴더",
     "아무 버튼이나 키를 누르면 계속합니다", {L"malgun.ttf", L"gulim.ttc", nullptr}},
    {"ru", LANG_RUSSIAN,  // sin revisar
     "Версия Gatcha Force для Windows ещё находится в разработке. Если вы найдёте ошибку, пожалуйста, сообщите о ней "
     "через RecompLauncher, на странице игры {where}: это мне очень поможет. Спасибо за тестирование!",
     "Приложите к сообщению журналы. Для каждого сеанса есть папка с датой и временем, они находятся здесь:",
     "в папке logs внутри папки Gatcha Force",
     "Нажмите любую кнопку или клавишу, чтобы продолжить", {L"segoeui.ttf", nullptr, nullptr}},
};

size_t find_language(std::string_view code) {
  if (code.empty()) {
    const LANGID id = GetUserDefaultUILanguage();
    const WORD sub = SUBLANGID(id);
    if (PRIMARYLANGID(id) == LANG_CHINESE && sub != SUBLANG_CHINESE_SIMPLIFIED && sub != SUBLANG_CHINESE_SINGAPORE)
      return 0;  // el tradicional no está
    for (size_t i = 0; i < std::size(kLanguages); ++i)
      if (kLanguages[i].id == PRIMARYLANGID(id))
        return i;
    return 0;
  }
  for (size_t i = 0; i < std::size(kLanguages); ++i)
    if (code == kLanguages[i].code)
      return i;
  return 0;
}

// Un carácter UTF-8. Avanza `p`.
uint32_t next(const char*& p) {
  const auto c = uint8_t(*p++);
  const int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
  uint32_t out = more == 0 ? c : c & (0x3Fu >> more);
  for (int i = 0; i < more && (*p & 0xC0) == 0x80; ++i)
    out = out << 6 | (uint8_t(*p++) & 0x3F);
  return out;
}

// El japonés y el chino se parten entre dos caracteres cualesquiera; el coreano, como los demás, por los espacios.
bool breaks_anywhere(uint32_t c) { return (c >= 0x3000 && c < 0xA000) || (c >= 0xFF00 && c < 0xFFF0); }
// Lo que no puede empezar una línea.
bool closes(uint32_t c) {
  for (const uint32_t x : {0x3001u, 0x3002u, 0x30FCu, 0x3063u, 0x3083u, 0x3085u, 0x3087u, 0x30C3u, 0x30E3u, 0x30E5u, 0x30E7u, 0xFF01u, 0xFF0Cu, 0xFF1Au, 0xFF1Fu})
    if (c == x)
      return true;
  return false;
}

struct Piece {
  std::string text;
  bool space = false;  // hay un espacio delante
  bool where = false;
};

std::vector<Piece> split(std::string_view text) {
  std::vector<Piece> out;
  const std::string all(text);
  bool space = false, fresh = true;
  for (const char* p = all.c_str(); *p;) {
    if (all.compare(size_t(p - all.c_str()), 7, "{where}") == 0) {
      out.push_back({kWhere, space, true});
      p += 7;
      space = false, fresh = false;
      // El signo que la sigue va pegado, pero no es parte de ella.
      continue;
    }
    const char* start = p;
    const uint32_t c = next(p);
    if (c == ' ') {
      space = fresh = true;
      continue;
    }
    const bool any = breaks_anywhere(c);
    if ((fresh || (any && !closes(c)) || out.empty()))
      out.push_back({"", space, false});
    else if (out.back().where)
      out.push_back({"\x01", false, false});  // pegado a ella
    out.back().text.append(start, p);
    space = false;
    fresh = any;
    if (fresh && *p) {  // lo que no puede empezar una línea se queda con el anterior
      const char* q = p;
      if (closes(next(q)))
        fresh = false;
    }
  }
  return out;
}

}  // namespace

void Notice::prepare(std::string_view language, const std::string& logs) {
  language_ = find_language(language);
  if (!logs.empty()) {
    std::string base = logs;
    std::replace(base.begin(), base.end(), '/', '\\');
    while (!base.empty() && base.back() == '\\')
      base.pop_back();
    folder_ = base;
  }
}

void Notice::load_font(ImFont* title) {
  title_ = title;
  const auto read = [](const std::wstring& path) {
    std::vector<uint8_t> data;
    if (FILE* f = _wfopen(path.c_str(), L"rb")) {
      std::fseek(f, 0, SEEK_END);
      data.resize(size_t(std::max(0l, std::ftell(f))));
      std::rewind(f);
      data.resize(std::fread(data.data(), 1, data.size(), f));
      std::fclose(f);
    }
    return data;
  };
  wchar_t windows[MAX_PATH] = {};
  GetWindowsDirectoryW(windows, MAX_PATH);
  const std::wstring folder = std::wstring(windows) + L"\\Fonts\\";
  // ImGui las lee mientras exista el atlas.
  static std::vector<std::vector<uint8_t>> files;
  std::vector<uint8_t> main;
  for (const wchar_t* name : kLanguages[language_].fonts)
    if (name && main.empty())
      main = read(folder + name);
  if (main.empty() && kLanguages[language_].fonts[0]) {
    std::printf("[aviso] Windows no tiene letra para «%s»: sale en inglés\n", kLanguages[language_].code);
    language_ = 0;
  }
  if (main.empty()) {
    const char* base = SDL_GetBasePath();
    const std::string path = std::string(base ? base : "") + "DroidSans.ttf";
    size_t size = 0;
    if (void* p = SDL_LoadFile(path.c_str(), &size)) {
      main.assign(static_cast<uint8_t*>(p), static_cast<uint8_t*>(p) + size);
      SDL_free(p);
    }
  }
  if (main.empty())
    return;  // se queda la de ImGui

  // Solo los caracteres que se van a dibujar: una letra china entera no cabe en el atlas.
  const Language& l = kLanguages[language_];
  static ImVector<ImWchar> ranges, path_ranges;
  ImFontGlyphRangesBuilder wanted;
  wanted.AddRanges(ImGui::GetIO().Fonts->GetGlyphRangesDefault());
  for (const char* t : {l.state, l.logs, l.unknown, l.any, kWhere})
    wanted.AddText(t);
  wanted.AddText(folder_.c_str());
  ranges.clear();
  wanted.BuildRanges(&ranges);
  ImFontConfig config;
  config.FontDataOwnedByAtlas = false;
  files.push_back(std::move(main));
  ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
  text_ = atlas.AddFontFromMemoryTTF(files.back().data(), int(files.back().size()), kFontPixels, &config, ranges.Data);

  // La ruta puede llevar otro alfabeto que el del aviso, y Droid Sans no tiene la flecha de kWhere: lo que le falte a la letra sale de las de Windows.
  ImFontGlyphRangesBuilder path;
  bool other = false;
  for (const char* p : {folder_.c_str(), kWhere})
    while (*p)
      if (const uint32_t c = next(p); c > 0xFF && c < 0x10000)
        path.AddChar(ImWchar(c)), other = true;
  if (!other)
    return;
  path_ranges.clear();
  path.BuildRanges(&path_ranges);
  config.MergeMode = true;
  for (const wchar_t* name : {L"segoeui.ttf", L"YuGothM.ttc", L"malgun.ttf", L"msyh.ttc"})
    if (auto data = read(folder + name); !data.empty()) {
      files.push_back(std::move(data));
      atlas.AddFontFromMemoryTTF(files.back().data(), int(files.back().size()), kFontPixels, &config, path_ranges.Data);
    }
}

void Notice::open() {
  visible_ = true;
  since_ = std::chrono::steady_clock::now();
}

bool Notice::event(const SDL_Event& e) {
  if (!visible_)
    return false;
  bool pressed = false;
  switch (e.type) {
  case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
  case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_BUTTON_DOWN: pressed = true; break;
  case SDL_EVENT_KEY_DOWN: {  // las de cambiar de ventana no cuentan, ni Alt con otra
    const SDL_Scancode k = e.key.scancode;
    pressed = !e.key.repeat && (e.key.mod & SDL_KMOD_ALT) == 0 && k != SDL_SCANCODE_LALT && k != SDL_SCANCODE_RALT &&
              k != SDL_SCANCODE_LGUI && k != SDL_SCANCODE_RGUI;
    break;
  }
  default: break;
  }
  if (!pressed)
    return false;
  if (std::chrono::steady_clock::now() - since_ >= kGrace)
    visible_ = false;
  return true;
}

void Notice::draw() const {
  if (!visible_)
    return;
  const Language& l = kLanguages[language_];
  ImDrawList& list = *ImGui::GetForegroundDrawList();
  const ImVec2 screen = ImGui::GetIO().DisplaySize;
  const float s = std::min(screen.y / 720.f, screen.x / 960.f);
  ImFont* title = title_ ? title_ : ImGui::GetFont();
  ImFont* plain = text_ ? text_ : ImGui::GetFont();
  constexpr ImU32 kYellow = IM_COL32(232, 205, 24, 255), kWhite = IM_COL32(255, 255, 255, 255), kCyan = IM_COL32(37, 201, 232, 255),
                  kGray = IM_COL32(170, 182, 205, 255);
  constexpr float kTitle = 46, kBody = 27, kSmall = 22, kLine = 40, kSmallLine = 31, kPad = 40, kWidth = 860;
  const auto width = [&](ImFont* f, float size, const std::string& t) { return f->CalcTextSizeA(size * s, FLT_MAX, 0, t.c_str()).x / s; };

  // Párrafos en líneas, medidas antes de dibujar para centrar el cuadro.
  struct Word { std::string text; float x; bool where; };
  struct Line { std::vector<Word> words; float width; };
  const float inner = kWidth - 2 * kPad;
  const auto wrap_to = [&](std::string_view text, float size, float limit) {
    std::vector<Line> lines{{}};
    const float gap = width(plain, size, " ");
    const std::vector<Piece> pieces = split(text);
    for (size_t i = 0; i < pieces.size(); ++i) {
      const bool glued = pieces[i].text[0] == '\x01';
      const std::string t = glued ? pieces[i].text.substr(1) : pieces[i].text;
      const float w = width(plain, size, t);
      const float before = pieces[i].space && !lines.back().words.empty() ? gap : 0;
      if (!glued && !lines.back().words.empty() && lines.back().width + before + w > limit)
        lines.push_back({});
      const float x = lines.back().words.empty() ? 0 : lines.back().width + before;
      lines.back().words.push_back({t, x, pieces[i].where});
      lines.back().width = x + w;
    }
    return lines;
  };
  // Líneas parejas: lo más estrecho que no añada ninguna. Así no queda una palabra sola en la última.
  const auto wrap = [&](std::string_view text, float size) {
    std::vector<Line> best = wrap_to(text, size, inner);
    for (float limit = inner - 20; limit > inner / 2; limit -= 20) {
      std::vector<Line> lines = wrap_to(text, size, limit);
      if (lines.size() > best.size())
        break;
      best = std::move(lines);
    }
    return best;
  };
  const std::vector<Line> state = wrap(l.state, kBody), logs = wrap(l.logs, kSmall);
  const std::string folder = folder_.empty() ? l.unknown : folder_;
  const float height = kPad + kTitle + 24 + float(state.size()) * kLine + kPad + kSmall + 30 + 18 + float(logs.size() + 1) * kSmallLine;
  const float left = (screen.x - kWidth * s) / 2, top = (screen.y - height * s) / 2;
  const auto put = [&](ImFont* f, float x, float y, float size, ImU32 color, const std::string& t) {
    const ImVec2 at{left + x * s, top + y * s};
    list.AddText(f, size * s, {at.x + 2 * s, at.y + 2 * s}, IM_COL32(0, 0, 0, 200), t.c_str());
    list.AddText(f, size * s, at, color, t.c_str());
  };
  const auto center = [&](ImFont* f, float y, float size, ImU32 color, const std::string& t) {
    const float w = width(f, size, t), fit = std::min(1.f, inner / std::max(1.f, w));  // una ruta larga se encoge
    put(f, (kWidth - w * fit) / 2, y + size * (1 - fit) / 2, size * fit, color, t);
  };
  list.AddRectFilled({0, 0}, screen, IM_COL32(0, 0, 0, 255));
  list.AddRectFilled({left, top}, {left + kWidth * s, top + height * s}, IM_COL32(20, 26, 42, 255), 18 * s);
  list.AddRect({left, top}, {left + kWidth * s, top + height * s}, kYellow, 18 * s, 0, 4 * s);
  float y = kPad;
  center(title, y, kTitle, kYellow, "Gatcha Force " GATCHA_VERSION);
  y += kTitle + 24;
  const auto paragraph = [&](const std::vector<Line>& lines, float size, float step, ImU32 color) {
    for (const Line& line : lines) {
      for (const Word& w : line.words)
        put(plain, (kWidth - line.width) / 2 + w.x, y, size, w.where ? kCyan : color, w.text);
      y += step;
    }
  };
  paragraph(state, kBody, kLine, kWhite);
  y += 18;
  paragraph(logs, kSmall, kSmallLine, kGray);
  center(plain, y, kSmall, kCyan, folder);
  y += kSmallLine;
  y += kPad - 10;
  center(plain, y, kSmall, kYellow, l.any);
}

}  // namespace gatcha
