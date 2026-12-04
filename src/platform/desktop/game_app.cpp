// Desktop game: window, keyboard and the flow from one screen to the next.

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <optional>
#include <set>
#include <string>
#include <string_view>

#include "core/frame_limiter.h"
#include "core/key_map.h"
#include "extractor/formats.h"
#include "platform/desktop/audio.h"
#include "platform/desktop/bezel_data.h"
#include "platform/desktop/game_app.h"
#include "platform/desktop/library.h"
#include "platform/engine_api.h"
#include "render/gl.h"

namespace piu::desktop {
namespace {

// 2nd STAGE.CFG: OFFSET 5 is the CD track of CD_ID 1, so a song plays CD_ID + 4
// (the same number the charts carry at 0x110).
constexpr int kTrackOffset = 4;
constexpr int kIntroTrack = 1;
constexpr int kHelpTrack = 3;

struct SongTrack {
  const char* name;
  int id;
};
// TRACK lines of the 2nd's STAGE.CFG: CD_ID and the .RES of its BGA.
constexpr SongTrack kSongTracks[] = {
    {"ignition", 1}, {"hypnosis", 2}, {"tyk01001", 3}, {"no", 4},        {"koul", 5},     {"last", 6},
    {"yh0303", 7},   {"rewind", 8},   {"funky", 9},    {"iyah", 10},     {"hot1", 11},    {"ses", 12},
    {"gunmo", 13},   {"rapkyo", 14},  {"tyk02001", 15}, {"yh0101", 16},  {"nova2", 17},   {"fever", 18},
    {"hansband", 19}, {"click_b", 20}, {"tellme", 21}, {"tyk03001", 22}};

struct DemoSong {
  const char* chart;
  int cd;
};
// Demo i is song i % 4 of stage i / 4 in SINGLE, its "_2" chart. The ten
// that the counter (0-9) reaches, from the 2nd's STAGE.CFG.
constexpr DemoSong kDemoSongs[10] = {{"luv_ez_2", 12}, {"tm_ez_2", 21}, {"sil_ez_2", 4}, {"rap_2", 14},
                                     {"crs_ez_2", 3},  {"ho_ez_2", 19}, {"rw_ez_2", 8},  {"git_ez_2", 11},
                                     {"sa_ez_2", 22},  {"jpd_ez_2", 18}};

// The name of a key, the way the layout stores it. Empty for keys that cannot be assigned.
std::string key_code(SDL_Scancode code) {
  if (code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z) return std::string("Key") + static_cast<char>('A' + (code - SDL_SCANCODE_A));
  if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_9) return std::string("Digit") + static_cast<char>('1' + (code - SDL_SCANCODE_1));
  if (code >= SDL_SCANCODE_KP_1 && code <= SDL_SCANCODE_KP_9) return std::string("Numpad") + static_cast<char>('1' + (code - SDL_SCANCODE_KP_1));
  if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F12) return "F" + std::to_string(code - SDL_SCANCODE_F1 + 1);
  switch (code) {
    case SDL_SCANCODE_0: return "Digit0";
    case SDL_SCANCODE_KP_0: return "Numpad0";
    case SDL_SCANCODE_MINUS: return "Minus";
    case SDL_SCANCODE_EQUALS: return "Equal";
    case SDL_SCANCODE_LEFTBRACKET: return "BracketLeft";
    case SDL_SCANCODE_RIGHTBRACKET: return "BracketRight";
    case SDL_SCANCODE_BACKSLASH: return "Backslash";
    case SDL_SCANCODE_SEMICOLON: return "Semicolon";
    case SDL_SCANCODE_APOSTROPHE: return "Quote";
    case SDL_SCANCODE_GRAVE: return "Backquote";
    case SDL_SCANCODE_COMMA: return "Comma";
    case SDL_SCANCODE_PERIOD: return "Period";
    case SDL_SCANCODE_SLASH: return "Slash";
    case SDL_SCANCODE_SPACE: return "Space";
    case SDL_SCANCODE_RETURN: return "Enter";
    case SDL_SCANCODE_TAB: return "Tab";
    case SDL_SCANCODE_BACKSPACE: return "Backspace";
    case SDL_SCANCODE_LSHIFT: return "ShiftLeft";
    case SDL_SCANCODE_RSHIFT: return "ShiftRight";
    case SDL_SCANCODE_LCTRL: return "ControlLeft";
    case SDL_SCANCODE_RCTRL: return "ControlRight";
    case SDL_SCANCODE_LALT: return "AltLeft";
    case SDL_SCANCODE_RALT: return "AltRight";
    case SDL_SCANCODE_CAPSLOCK: return "CapsLock";
    case SDL_SCANCODE_UP: return "ArrowUp";
    case SDL_SCANCODE_DOWN: return "ArrowDown";
    case SDL_SCANCODE_LEFT: return "ArrowLeft";
    case SDL_SCANCODE_RIGHT: return "ArrowRight";
    case SDL_SCANCODE_INSERT: return "Insert";
    case SDL_SCANCODE_DELETE: return "Delete";
    case SDL_SCANCODE_HOME: return "Home";
    case SDL_SCANCODE_END: return "End";
    case SDL_SCANCODE_PAGEUP: return "PageUp";
    case SDL_SCANCODE_PAGEDOWN: return "PageDown";
    case SDL_SCANCODE_KP_ENTER: return "NumpadEnter";
    case SDL_SCANCODE_KP_PLUS: return "NumpadAdd";
    case SDL_SCANCODE_KP_MINUS: return "NumpadSubtract";
    case SDL_SCANCODE_KP_MULTIPLY: return "NumpadMultiply";
    case SDL_SCANCODE_KP_DIVIDE: return "NumpadDivide";
    case SDL_SCANCODE_KP_PERIOD: return "NumpadDecimal";
    default: return {};
  }
}

std::string base_name(std::string_view name) {
  while (!name.empty() && std::isspace(static_cast<unsigned char>(name.front()))) name.remove_prefix(1);
  while (!name.empty() && std::isspace(static_cast<unsigned char>(name.back()))) name.remove_suffix(1);
  const std::size_t slash = name.find_last_of("\\/");
  if (slash != std::string_view::npos) name.remove_prefix(slash + 1);
  const std::size_t dot = name.rfind('.');
  if (dot != std::string_view::npos) name = name.substr(0, dot);
  std::string out(name);
  std::transform(out.begin(), out.end(), out.begin(),
                 [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); });
  return out;
}

// The launcher closes as this window opens, and the system may then bring another application
// forward. For this long the window insists on being in front.
constexpr double kFocusClaimMs = 2000.0;
constexpr double kFocusRetryMs = 150.0;

const char* track_key_prefix = "wav:track";

std::string track_key(int track) {
  std::string number = std::to_string(track);
  if (number.size() < 2) number.insert(0, 1, '0');
  return track_key_prefix + number;
}

// The flow of the machine, the same one web/shell.html runs in the browser.
class GameApp {
 public:
  GameExit run();
  GameExit run_key_map();
  GameExit run_calibration();

 private:
  enum class Flow { kNone, kHelp, kSelect, kGame };

  bool start_video();
  void claim_focus();
  bool create_window(const Settings& settings, int width, int height);
  double input_time_ = 0.0;
  double now() const;
  bool load_flow();
  void load_dancer();
  void restore_machine_settings();
  void apply_machine_settings();
  void save_machine_settings();

  void load_bezel();
  void provide_assets();
  void provide_texture(const std::string& key);
  void provide_sprite(const std::string& key);
  bool play_track(int track, bool loop = false);

  bool start_attract();
  bool prepare_flow();
  void back_to_attract();
  void start_credit(int players);
  void begin_select();
  void handle_select_events();
  void play_selected();
  void start_demo(int index);
  void end_demo();
  void handle_attract_events();
  void open_service();
  void close_service();
  void end_song();
  void finish_results();
  void frame();
  void handle_key(const SDL_KeyboardEvent& key, bool down);
  void release_held();
  std::string read_or(const char* key, const char* fallback);
  bool prepare_song(const std::string& chart, const std::string& bga);

  SDL_Window* window_ = nullptr;
  Settings settings_;
  KeyMap keys_;
  Library library_;
  Audio audio_;
  std::set<int> held_;
  Uint64 clock_base_ = 0;
  double clock_scale_ = 0.0;
  double focus_deadline_ = 0.0;
  // The swap waits for the display, which refreshes at a multiple of 60 Hz: draw at once
  // and let it pace the frames (see wait_for_frame).
  bool vsync_display_ = false;
  bool display_paced_ = false;
  int fast_swaps_ = 0;
  // When the last swap returned, to measure how long each frame lasts on screen.
  Uint64 last_swap_ = 0;
  bool wait_for_frame();
  void after_swap(Uint64 before);
  double next_focus_try_ = 0.0;

  bool running_ = true;
  GameExit exit_ = GameExit::kQuit;
  bool playing_ = false;
  bool has_audio_ = false;
  bool in_results_ = false;
  bool in_service_ = false;
  bool in_attract_ = false;
  bool in_demo_ = false;
  int last_stage_ = 1;
  Flow flow_ = Flow::kNone;
  // Why the first screens could not start, shown to the player.
  std::string start_problem_;
  bool flow_ready_ = false;
  bool dancer_ready_ = false;
};

double GameApp::now() const { return static_cast<double>(SDL_GetPerformanceCounter() - clock_base_) * clock_scale_; }

bool GameApp::create_window(const Settings& settings, int width, int height) {
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);

  const Uint32 mode = settings.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : SDL_WINDOW_RESIZABLE;
  const Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_ALLOW_HIGHDPI | mode;
  window_ = SDL_CreateWindow("Open It UP: 2nd Reimplementation", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height, flags);
  if (window_ == nullptr) {
    // Some systems have no multisampling; the game looks the same otherwise.
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
    window_ = SDL_CreateWindow("Open It UP: 2nd Reimplementation", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, width, height, flags);
  }
  if (window_ == nullptr || SDL_GL_CreateContext(window_) == nullptr) return false;
#if defined(_WIN32)
  if (!load_gl_functions()) return false;
#endif
  SDL_DisplayMode display{};
  const bool known_display = SDL_GetDesktopDisplayMode(SDL_GetWindowDisplayIndex(window_), &display) == 0;
  const bool swap_set = SDL_GL_SetSwapInterval(known_display ? piu::display_swap_interval(display.refresh_rate) : 1) == 0;
  vsync_display_ = swap_set && known_display && piu::display_paces_60(display.refresh_rate);
  display_paced_ = vsync_display_;
  if (settings.fullscreen) SDL_ShowCursor(SDL_DISABLE);
  focus_deadline_ = now() + kFocusClaimMs;
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  return true;
}

void GameApp::restore_machine_settings() {
  if (!settings_.machine) return;
  const std::vector<int>& v = *settings_.machine;
  piu_settings_load_values(v.data(), static_cast<int>(v.size()));
}

void GameApp::apply_machine_settings() { piu_coin_configure(piu_settings_get(5), piu_settings_get(0) == 1 ? 1 : 0); }

void GameApp::save_machine_settings() {
  std::vector<int> values;
  for (int i = 0; i < piu_settings_count(); ++i) values.push_back(piu_settings_get(i));
  if (settings_.machine && *settings_.machine == values) return;
  settings_.machine = values;
  save_settings(settings_);
}

// The frame of the CRT mode lives in Data/crt/bezel.png. The game writes the one it carries
// there the first time; if the player puts another PNG there, that one is used.
void GameApp::load_bezel() {
  namespace fs = std::filesystem;
  const fs::path path = data_folder() / "crt" / "bezel.png";
  std::error_code error;
  if (!fs::exists(path, error)) {
    fs::create_directories(path.parent_path(), error);
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(kBezelPng), static_cast<std::streamsize>(kBezelPngSize));
  }
  if (const std::optional<std::string> bytes = read_file(path)) {
    if (piu_set_bezel(bytes->data(), static_cast<int>(bytes->size())) != 0) return;
    std::fprintf(stderr, "%s has no see-through window; using the bezel that comes with the game.\n", path.string().c_str());
  }
  piu_set_bezel(reinterpret_cast<const char*>(kBezelPng), static_cast<int>(kBezelPngSize));
}

void GameApp::provide_texture(const std::string& key) {
  // 2nd: the texture list reuses any texture already loaded with the same name.
  // PIU.DAT's 35 (hfont1, hfont2 and the 33 of PIU.MTL) are loaded at power-on
  // and never freed, so a .RES texture with one of those names is never read: START's
  // "arrow05.tga" and GAMEVIEW's "f.tga" are PIU.DAT's.
  const std::size_t slash = key.find('/');
  const auto* path = slash != std::string::npos ? library_.find("png:" + key.substr(slash + 1)) : nullptr;
  if (path == nullptr) path = library_.find("png:" + key);
  if (path == nullptr && key == "white") {
    // The 2nd's PIU.DAT has no WHITE.PTX; one white pixel stands in for it.
    static const std::uint8_t kWhite[4] = {255, 255, 255, 255};
    piu_begin_texture(key.c_str(), 1, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, kWhite);
    return;
  }
  const std::optional<std::string> bytes = path != nullptr ? read_file(*path) : std::nullopt;
  const std::optional<extract::Image> image =
      bytes ? extract::decode_stored_png(reinterpret_cast<const std::uint8_t*>(bytes->data()), bytes->size()) : std::nullopt;
  if (!image) {
    piu_missing_texture(key.c_str());
    return;
  }
  piu_begin_texture(key.c_str(), image->width, image->height);
  const GLenum format = image->channels == 4 ? GL_RGBA : GL_RGB;
  glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(format), image->width, image->height, 0, format, GL_UNSIGNED_BYTE, image->pixels.data());
}

void GameApp::provide_sprite(const std::string& key) {
  const auto* path = library_.find("spr:" + key);
  const std::optional<std::string> text = path != nullptr ? read_file(*path) : std::nullopt;
  if (!text) {
    piu_missing_sprite(key.c_str());
    return;
  }
  piu_provide_sprite(key.c_str(), text->data(), static_cast<int>(text->size()));
}

void GameApp::provide_assets() {
  for (;;) {
    const char* pointer = piu_next_asset();
    if (pointer == nullptr) return;
    const std::string request = pointer;
    if (request.rfind("spr:", 0) == 0) provide_sprite(request.substr(4));
    else provide_texture(request.substr(4));
  }
}

bool GameApp::play_track(int track, bool loop) {
  const auto* path = library_.find(track_key(track));
  return path != nullptr && audio_.play_music(*path, loop);
}

std::string GameApp::read_or(const char* key, const char* fallback) {
  const auto* path = library_.find(key);
  const std::optional<std::string> text = path != nullptr ? read_file(*path) : std::nullopt;
  return text ? *text : fallback;
}

bool GameApp::prepare_flow() {
  // 2nd: md_sel1 under the md_sel2 of the LANGUAGE setting
  // (0 KOREA, 1 ENGLISH, 2 CHINA, anything else KOREA).
  const int language = piu_settings_get(8);
  const char* const overlay = language == 1 ? "bga:md_sel2e" : language == 2 ? "bga:md_sel2c" : "bga:md_sel2k";
  const std::string keys[] = {"cfg:stage", "bga:md_sel1", overlay, "bga:cdsel", "bga:help"};
  std::string data[5];
  for (int i = 0; i < 5; ++i) {
    const auto* path = library_.find(keys[i]);
    const std::optional<std::string> text = path != nullptr ? read_file(*path) : std::nullopt;
    if (!text) {
      start_problem_ = keys[i] + " is not in the library";
      return false;
    }
    data[i] = *text;
  }
  const auto size = [](const std::string& s) { return static_cast<int>(s.size()); };
  if (piu_flow_prepare(data[0].data(), size(data[0]), data[1].data(), size(data[1]), data[2].data(), size(data[2]),
                       data[3].data(), size(data[3]), data[4].data(), size(data[4])) == 0) {
    start_problem_ = "stage.cfg or the selection screens could not be read";
    return false;
  }
  return true;
}

void GameApp::load_dancer() {
  // 2nd: the dancer of REMIX. Loaded at power-on, since every chart's stage cues move
  // its camera. Without its files REMIX simply has no background.
  static const char* const kNames[] = {"rage.3dm", "rage.con", "nonstop.cam"};
  for (const char* name : kNames) {
    const auto* path = library_.find(std::string("dancer:") + name);
    const std::optional<std::string> bytes = path != nullptr ? read_file(*path) : std::nullopt;
    if (!bytes) {
      std::fprintf(stderr, "Dancer not available: dancer/%s is missing.\n", name);
      return;
    }
    piu_dancer_file(name, bytes->data(), static_cast<int>(bytes->size()));
  }
  if (const auto* path = library_.find("cfg:mtl")) {
    if (const std::optional<std::string> bytes = read_file(*path)) piu_dancer_file("piu.mtl", bytes->data(), static_cast<int>(bytes->size()));
  }
  for (int n = 0; n < 40; ++n) {
    for (const char* extension : {".mcf", ".ski"}) {
      char name[16];
      std::snprintf(name, sizeof(name), "b%02d%s", n, extension);
      if (const auto* path = library_.find(std::string("dancer:") + name)) {
        if (const std::optional<std::string> bytes = read_file(*path)) piu_dancer_file(name, bytes->data(), static_cast<int>(bytes->size()));
      }
    }
  }
  dancer_ready_ = piu_dancer_load() != 0;
  if (!dancer_ready_) std::fprintf(stderr, "Dancer not available: its files could not be read.\n");
}

bool GameApp::start_attract() {
  if (in_attract_) return true;
  const std::string andamiro = read_or("bga:andamiro", "");
  const std::string start = read_or("bga:start", "");
  if (andamiro.empty() || start.empty()) {
    start_problem_ = andamiro.empty() ? "bga:andamiro is not in the library" : "bga:start is not in the library";
    return false;
  }
  if (piu_attract_prepare(andamiro.data(), static_cast<int>(andamiro.size()), start.data(), static_cast<int>(start.size())) == 0) {
    start_problem_ = "andamiro or start could not be read";
    return false;
  }
  flow_ready_ = prepare_flow();
  if (!flow_ready_) std::fprintf(stderr, "Selection not ready yet: %s.\n", start_problem_.c_str());
  provide_assets();
  piu_attract_begin(now());
  in_attract_ = true;
  return true;
}

void GameApp::back_to_attract() {
  flow_ = Flow::kNone;
  playing_ = false;
  in_results_ = false;
  audio_.stop_music();
  piu_flow_to_attract(now());
}

void GameApp::start_credit(int players) {
  piu_flow_new_credit(players);
  // 2nd: SHOW HELP is a plain OFF/ON byte, ON after the EEPROM reset.
  if (piu_settings_get(3) != 0) {
    flow_ = Flow::kHelp;
    piu_help_begin(now());
    play_track(kHelpTrack);
  } else {
    begin_select();
  }
}

void GameApp::begin_select() {
  flow_ = Flow::kSelect;
  audio_.stop_music();
  piu_select_begin(now());
}

void GameApp::handle_select_events() {
  for (;;) {
    const int event = piu_select_event();
    if (event == 0) return;
    if (event >= 1 && event <= 3) play_track(piu_select_track());
    else if (event == 4) audio_.stop_music();
    else if (event == 5) {
      piu_select_request_title();
      provide_assets();
      if (flow_ == Flow::kSelect) piu_select_title_ready();
    } else if (event == 6) {
      play_selected();
      return;
    }
  }
}

bool GameApp::prepare_song(const std::string& chart, const std::string& bga) {
  const std::string gameview = read_or("bga:gameview", "{}");
  return piu_prepare(chart.data(), static_cast<int>(chart.size()), bga.data(), static_cast<int>(bga.size()), gameview.data(),
                     static_cast<int>(gameview.size())) != 0;
}

void GameApp::play_selected() {
  flow_ = Flow::kGame;
  const std::string chart_name = base_name(piu_select_text(0));
  const std::string bga_name = base_name(piu_select_text(1));
  const auto* chart_path = library_.find_chart(chart_name);
  const int players = piu_select_play_players();
  const int level = piu_select_level();
  const int stage = piu_flow_stage();
  // The mode's flag joins the option word (REMIXDB is Double and REMIX at once;
  // EVENT takes the flag of the list it chose from).
  const int flag = piu_select_flag();
  const int p1 = piu_select_word(0);
  const int p2 = piu_select_word(1) | flag | players;
  piu_select_end();
  // writes the CLEAR CONDITION counters to the EEPROM as soon as they move.
  save_machine_settings();

  const bool is_remix = bga_name.rfind("remix", 0) == 0;
  const bool is_battle = bga_name.rfind("bat", 0) == 0;
  const std::string bga_key = "bga:" + bga_name;
  if (chart_path == nullptr || (!is_remix && !is_battle && !library_.has(bga_key))) {
    back_to_attract();
    return;
  }
  const std::optional<std::string> chart = read_file(*chart_path);
  const std::string bga = is_remix || is_battle ? R"({"layers":[]})" : read_or(bga_key.c_str(), "");
  if (!chart || !prepare_song(*chart, bga)) {
    back_to_attract();
    return;
  }
  // 2nd: REMIX (0x800) draws the dancer instead of a BGA.
  int use_flight = 0;
  if ((flag & 0x800) != 0 && dancer_ready_) {
    piu_dancer_song(chart_name.c_str());
    use_flight = 1;
  }
  provide_assets();

  // 2nd: the chart names its own CD track.
  const bool has_sound = play_track(piu_chart_track());
  has_audio_ = has_sound;
  const int machine = piu_settings_get(1);
  const std::string source = chart_name + ".stf";
  const int margin = machine == 0 ? 0 : std::min(5, piu_chart_margin(source.c_str()) + (machine == 2 ? 1 : 0));
  last_stage_ = stage;
  const int double_play = (flag & 4) != 0 ? 1 : 0;
  const int right_only = players == 2 && double_play == 0 ? 1 : 0;
  const double time = now();
  if (piu_begin(p1, p2, margin, double_play, stage, level, use_flight, static_cast<unsigned>(std::time(nullptr)), 0, right_only, time,
                has_sound ? std::max(0.0, audio_.music_ms(time)) : 0.0) != 0) {
    playing_ = true;
  } else {
    back_to_attract();
  }
}

void GameApp::start_demo(int index) {
  const DemoSong& demo = kDemoSongs[std::clamp(index, 0, 9)];
  const auto* chart_path = library_.find_chart(demo.chart);
  std::string bga_key;
  for (const SongTrack& track : kSongTracks) {
    if (track.id == demo.cd) bga_key = std::string("bga:") + track.name;
  }
  const auto* bga_path = bga_key.empty() ? nullptr : library_.find(bga_key);
  const std::optional<std::string> chart = chart_path != nullptr ? read_file(*chart_path) : std::nullopt;
  const std::optional<std::string> bga = bga_path != nullptr ? read_file(*bga_path) : std::nullopt;
  if (!chart || !bga || !prepare_song(*chart, *bga)) {
    piu_attract_demo_done(now());
    return;
  }
  provide_assets();
  if (!in_attract_) return;
  const bool has_sound = piu_settings_get(4) == 1 && play_track(demo.cd + kTrackOffset);
  has_audio_ = has_sound;
  const int margin = piu_settings_get(1) == 2 ? 1 : 0;
  const double time = now();
  if (piu_begin(0, 0, margin, 0, 1, 0, 0, static_cast<unsigned>(std::time(nullptr)), 1, 0, time,
                has_sound ? std::max(0.0, audio_.music_ms(time)) : 0.0) != 0) {
    playing_ = true;
    in_demo_ = true;
  } else {
    piu_attract_demo_done(now());
  }
}

void GameApp::end_demo() {
  in_demo_ = false;
  playing_ = false;
  audio_.stop_music();
  piu_attract_demo_done(now());
}

void GameApp::handle_attract_events() {
  for (;;) {
    const int event = piu_attract_event();
    if (event == 0) return;
    if (event == 1) play_track(kIntroTrack);
    else if (event == 2) audio_.stop_music();
    else if (event == 3) start_demo(piu_attract_demo_index());
    else if (event == 4) {
      start_credit(piu_attract_players());
      return;
    }
  }
}

void GameApp::open_service() {
  flow_ = Flow::kNone;
  if (in_service_) return;
  if (playing_ || in_results_) {
    playing_ = in_results_ = false;
    audio_.pause_music();
    piu_stop();
    held_.clear();
  }
  piu_service_request();
  provide_assets();
  piu_service_open();
  in_service_ = true;
}

void GameApp::close_service() {
  in_service_ = false;
  held_.clear();
  audio_.pause_music();
  audio_.stop_sounds();
  save_machine_settings();
  apply_machine_settings();
  // Leaving the menu in EVENT mode pays two credits, as the original does.
  if (piu_settings_get(0) == 1) piu_coin_add(2);
  // Leaving the menu restarts the machine at the Andamiro screen.
  if (!start_attract()) running_ = false;
}

void GameApp::end_song() {
  if (!playing_) return;
  audio_.pause_music();
  playing_ = false;
  held_.clear();
  if (piu_show_results(last_stage_, now()) != 0) in_results_ = true;
  else back_to_attract();
}

void GameApp::finish_results() {
  in_results_ = false;
  if (piu_flow_game_over() != 0) back_to_attract();
  else begin_select();
}

void GameApp::release_held() {
  const double time = now();
  for (int panel : held_) piu_input(panel, 0, time);
  held_.clear();
}

void GameApp::handle_key(const SDL_KeyboardEvent& key, bool down) {
  const SDL_Scancode code = key.keysym.scancode;
  const double time = input_time_;
  const int action = keys_.action_for(key_code(code));
  if (action == kKeyTest && down && key.repeat == 0 && !in_service_) {
    if (in_attract_) {
      in_attract_ = false;
      in_demo_ = false;
      audio_.stop_music();
    }
    open_service();
    return;
  }
  if (in_service_ && (action == kKeyTest || action == kKeyService || action == kKeyClear)) {
    if (key.repeat == 0) piu_service_button(action == kKeyTest ? 0 : action == kKeyService ? 1 : 2, down ? 1 : 0);
    return;
  }
  if (action == kKeyCoin1 || action == kKeyCoin2) {
    if (down && key.repeat == 0) piu_coin_insert();
    return;
  }
  if (code == SDL_SCANCODE_ESCAPE && down && in_attract_) {
    exit_ = GameExit::kBackToLauncher;
    running_ = false;
    return;
  }
  const int panel = action >= 0 && action < 10 ? action : -1;
  if (panel < 0 || (!playing_ && !in_results_ && !in_service_ && !in_attract_)) return;
  // Work in progress: with no selection screens yet, nobody can join from the title.
  if (!flow_ready_ && in_attract_ && !playing_ && flow_ == Flow::kNone && (panel == 2 || panel == 7)) return;
  if (key.repeat != 0) return;
  if (down) held_.insert(panel);
  else held_.erase(panel);
  piu_input(panel, down ? 1 : 0, time);
}

void GameApp::frame() {
  const double time = now();
  int width = 1;
  int height = 1;
  SDL_GL_GetDrawableSize(window_, &width, &height);
  const double music = playing_ && has_audio_ ? audio_.music_ms(time) : -1.0;
  piu_frame(time, music, std::max(1, width), std::max(1, height));
  for (int code = piu_next_sound(); code >= 0; code = piu_next_sound()) audio_.play_sound(code);
  if (playing_ && piu_take_audio_stop() != 0) audio_.pause_music();
  if (in_demo_) {
    if (piu_finished() != 0) end_demo();
  } else if (playing_ && piu_finished() != 0) {
    end_song();
  }
  if (in_attract_ && flow_ == Flow::kNone) handle_attract_events();
  if (flow_ == Flow::kHelp && piu_help_finished() != 0) begin_select();
  if (flow_ == Flow::kSelect) handle_select_events();
  if (in_results_ && piu_results_finished() != 0) finish_results();
  if (in_service_) {
    const int track = piu_service_track();
    if (track == 0) audio_.pause_music();
    else if (track > 0) play_track(track);
    if (piu_service_finished() != 0) close_service();
  }
}

bool GameApp::wait_for_frame() {
  // On a 60 Hz (or 120 Hz) display the swap already waits for the right refresh. Sleeping
  // here as well, 1 ms at a time until the limiter allows the frame, could oversleep past
  // that refresh (the system may sleep several ms for 1) and show the last frame twice.
  if (display_paced_) return true;
  if (piu_frame_due(now()) != 0) return true;
  SDL_Delay(1);
  return false;
}

void GameApp::after_swap(Uint64 before) {
  const Uint64 after = SDL_GetPerformanceCounter();
  const double ms = static_cast<double>(after - before) * clock_scale_;
  const double frame_ms = last_swap_ != 0 ? static_cast<double>(after - last_swap_) * clock_scale_ : 1000.0;
  last_swap_ = after;
  if (display_paced_) {
    // A display that keeps the game at 60 returns from each swap about 16.7 ms after the
    // last one. Sooner means the game is running above 60: a hidden window, vsync turned off
    // by the system, or a 120 Hz display whose driver waits for one refresh instead of two.
    // Go back to the limiter until the display waits again.
    fast_swaps_ = frame_ms < 14.0 ? fast_swaps_ + 1 : 0;
    // (Showing the window again tries the display once more: see the main loop.)
    if (fast_swaps_ >= 10) display_paced_ = false;
    return;
  }
  // A hidden window does not wait for the display; do not spin.
  if (ms < 2.0) SDL_Delay(1);
}

void GameApp::claim_focus() {
  const double time = now();
  if (time > focus_deadline_ || time < next_focus_try_) return;
  next_focus_try_ = time + kFocusRetryMs;
  if ((SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) != 0) return;
  bring_application_to_front();
  SDL_RaiseWindow(window_);
}

bool GameApp::start_video() {
  SDL_SetMainReady();
  SDL_SetHint(SDL_HINT_WINDOWS_DPI_SCALING, "1");
  SDL_SetHint(SDL_HINT_FORCE_RAISEWINDOW, "1");
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER) != 0) return false;
  const auto frequency = static_cast<double>(SDL_GetPerformanceFrequency());
  // Same origin as the timestamps SDL puts on key events.
  clock_base_ = SDL_GetPerformanceCounter() - static_cast<Uint64>(static_cast<double>(SDL_GetTicks64()) * frequency / 1000.0);
  clock_scale_ = 1000.0 / frequency;
  return true;
}

GameExit GameApp::run_key_map() {
  if (!start_video()) return GameExit::kFailed;
  settings_ = load_settings();
  Settings windowed = settings_;
  windowed.fullscreen = false;
  if (!create_window(windowed, 640, 480) || piu_engine_start() == 0) {
    SDL_Quit();
    return GameExit::kFailed;
  }
  piu_keymap_open(settings_.keys.c_str(), settings_.language == "es" ? 1 : 0);

  while (piu_keymap_finished() == 0) {
    claim_focus();
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
      if (event.type == SDL_QUIT) {
        SDL_Quit();
        return GameExit::kQuit;
      }
      if (event.type == SDL_KEYDOWN && event.key.repeat == 0) {
        const std::string code = event.key.keysym.scancode == SDL_SCANCODE_ESCAPE ? "Escape" : key_code(event.key.keysym.scancode);
        if (!code.empty()) piu_keymap_key(code.c_str());
      } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
        int width = 1;
        int height = 1;
        SDL_GetWindowSize(window_, &width, &height);
        piu_keymap_click(event.button.x, event.button.y, width, height);
      }
    }
    if (!wait_for_frame()) continue;
    const Uint64 before = SDL_GetPerformanceCounter();
    int width = 1;
    int height = 1;
    SDL_GL_GetDrawableSize(window_, &width, &height);
    piu_frame(now(), -1.0, std::max(1, width), std::max(1, height));
    SDL_GL_SwapWindow(window_);
    after_swap(before);
  }
  if (piu_keymap_finished() == 1) {
    settings_.keys = piu_keymap_result();
    save_settings(settings_);
  }
  SDL_Quit();
  return GameExit::kBackToLauncher;
}

GameExit GameApp::run_calibration() {
  if (!start_video()) return GameExit::kFailed;
  settings_ = load_settings();
  Settings windowed = settings_;
  windowed.fullscreen = false;
  if (!create_window(windowed, 640, 480) || piu_engine_start() == 0) {
    SDL_Quit();
    return GameExit::kFailed;
  }
  audio_.open();
  piu_calibration_open(settings_.audio_offset_ms, settings_.language == "es" ? 1 : 0);
  const std::string track(piu_calibration_track(), static_cast<std::size_t>(piu_calibration_track_size()));

  bool beating = false;
  double last_poll = now();
  while (piu_calibration_finished() == 0) {
    claim_focus();
    const double polled_at = now();
    const double pressed_at = (last_poll + polled_at) / 2.0;
    last_poll = polled_at;
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
      if (event.type == SDL_QUIT) {
        audio_.close();
        SDL_Quit();
        return GameExit::kQuit;
      }
      if (event.type == SDL_KEYDOWN && event.key.repeat == 0) {
        if (event.key.keysym.scancode == SDL_SCANCODE_ESCAPE) piu_calibration_cancel();
        else piu_calibration_tap(pressed_at);
      } else if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
        int width = 1;
        int height = 1;
        SDL_GetWindowSize(window_, &width, &height);
        piu_calibration_click(event.button.x, event.button.y, width, height);
      }
    }
    const bool wanted = piu_calibration_wants_audio() != 0;
    if (wanted && !beating) audio_.play_music_data(track, true);
    if (!wanted && beating) audio_.stop_music();
    beating = wanted;
    if (!wait_for_frame()) continue;
    const Uint64 before = SDL_GetPerformanceCounter();
    int width = 1;
    int height = 1;
    SDL_GL_GetDrawableSize(window_, &width, &height);
    const double time = now();
    piu_frame(time, beating ? audio_.music_ms(time) : -1.0, std::max(1, width), std::max(1, height));
    SDL_GL_SwapWindow(window_);
    after_swap(before);
  }
  if (piu_calibration_finished() == 1) {
    settings_.audio_offset_ms = piu_calibration_result();
    save_settings(settings_);
  }
  audio_.close();
  SDL_Quit();
  return GameExit::kBackToLauncher;
}

GameExit GameApp::run() {
  if (!start_video()) return GameExit::kFailed;

  const auto fail = [&](const char* reason) {
    std::fprintf(stderr, "%s %s\n", reason, SDL_GetError());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Open It UP 2nd", reason, window_);
    audio_.close();
    SDL_Quit();
    return GameExit::kFailed;
  };
  settings_ = load_settings();
  if (!read_library_state().ready || !library_.open()) return fail("The game has not been extracted yet.");
  // Adaptive opens the window with the shape of the screen.
  int window_width = settings_.aspect == 1 ? 1280 : 960;
  SDL_DisplayMode desktop{};
  if (settings_.aspect == 2 && SDL_GetDesktopDisplayMode(0, &desktop) == 0 && desktop.h > 0) {
    window_width = static_cast<int>(720.0 * desktop.w / desktop.h + 0.5);
  }
  if (!create_window(settings_, window_width, 720)) return fail("The game window could not be opened.");
  if (piu_engine_start() == 0) return fail("OpenGL could not be started.");
  audio_.open();
  for (int i = 0; i < 256; ++i) {
    if (const auto* path = library_.find("sfx:" + std::to_string(i))) audio_.load_sound(i, *path);
  }
  keys_ = KeyMap::parse(settings_.keys).value_or(KeyMap());
  restore_machine_settings();
  apply_machine_settings();
  piu_set_wide(settings_.aspect);
  piu_set_crt_filter(settings_.effective_crt_filter());
  if (settings_.effective_crt_filter() == 2) load_bezel();
  piu_set_scene_opacity(settings_.scene_opacity);
  piu_set_unlock_all(settings_.unlock_all ? 1 : 0);
  piu_set_final_audition(settings_.final_audition ? 1 : 0);
  piu_set_auto_play(settings_.auto_play ? 1 : 0);
  piu_set_steady_hud(settings_.steady_hud ? 1 : 0);
  piu_set_audio_offset(settings_.audio_offset_ms);
  load_dancer();

  if (!start_attract()) {
    const std::string reason = "The game could not start: " + start_problem_ + ".";
    return fail(reason.c_str());
  }

  double last_poll = now();
  while (running_) {
    claim_focus();
    // Keys are only seen here, and waiting for the display can take a whole frame. A key
    // read now was pressed at some point since the last look; the midpoint removes the delay.
    const double polled_at = now();
    input_time_ = (last_poll + polled_at) / 2.0;
    last_poll = polled_at;
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
      if (event.type == SDL_QUIT) running_ = false;
      else if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) handle_key(event.key, event.type == SDL_KEYDOWN);
      else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) release_held();
      else if (event.type == SDL_WINDOWEVENT &&
               (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED || event.window.event == SDL_WINDOWEVENT_SHOWN ||
                event.window.event == SDL_WINDOWEVENT_RESTORED)) {
        display_paced_ = vsync_display_;
        fast_swaps_ = 0;
      }
    }
    if (!wait_for_frame()) continue;
    const Uint64 before = SDL_GetPerformanceCounter();
    frame();
    SDL_GL_SwapWindow(window_);
    after_swap(before);
  }

  audio_.close();
  SDL_Quit();
  return exit_;
}

}  // namespace

GameExit run_game() {
  GameApp app;
  return app.run();
}

GameExit run_calibration() {
  GameApp app;
  return app.run_calibration();
}

GameExit run_key_map() {
  GameApp app;
  return app.run_key_map();
}

}  // namespace piu::desktop
