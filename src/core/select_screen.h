// Mode and song selection, input codes and the help screen.

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/assets.h"
#include "core/bga_player.h"
#include "core/coins.h"
#include "core/credit_hud.h"
#include "core/draw_list.h"
#include "core/sound.h"
#include "core/stage_cfg.h"

namespace piu {

// Mode codes. 2nd: 0 SINGLE, 1 SINGLE starting further in, 2 DOUBLE,
// 3 REMIX, 4 BATTLE (Double's corner with two players); 5 REMIXDB, 6 secret, 7 EVENT.
inline constexpr int kModeEasy = 0;
inline constexpr int kModeHard = 1;
inline constexpr int kModeDouble = 2;
inline constexpr int kModeNonstop = 3;
inline constexpr int kModeBattle = 4;
inline constexpr int kModeRemixDouble = 5;
inline constexpr int kModeSecret = 6;
inline constexpr int kModeEvent = 7;

// What survives from one stage of a credit to the next.
struct SelectSession {
  int players = 0;  // Bit 0 is player 1, bit 1 is player 2.
  int stage = 0;    // 1 to 5.
  int mode = 0;
  // 2nd: the slot chosen last time and the letter of the last stage
  // (1 S to 6 F; player 2's when player 2 played).
  int previous_song = 9;
  int previous_letter = 0;
  // 2nd: Double earned its extra stage.
  bool extra_stage = false;
  // 2nd: the stage.cfg list (0 SINGLE, 1 DOUBLE, 2 REMIX, 3 REMIXDB) the two-CD
  // screen of EVENT and the secret mode was showing when the song was chosen.
  int browse_list = 0;
  std::array<std::uint32_t, 2> option_words{};
};

// The modes and CDs, and the title card that follows.
class SelectScreen {
 public:
  // kModeChosen is no longer sent: every mode has its music screen now.
  enum class Event { kPlayModeMusic, kPlaySelectMusic, kPreview, kStopMusic, kNeedTitle, kDone, kModeChosen };

  // 2nd: mode_bga is md_sel1.bga and music_bga the md_sel2 of the LANGUAGE setting,
  // drawn over it on the mode and music screens.
  // cd_bga is cdsel.bga. stage_number is STAGE NUMBER and counters the two
  // CLEAR CONDITION counters of the EEPROM, which the music screen reads and raises.
  SelectScreen(const StageConfig& config, const Bga& mode_bga, const Bga& music_bga, const Bga& cd_bga,
               const Assets& assets, CoinBox& coins, SelectSession& session, bool event_mode,
               int stage_number = 4, std::array<int, 2>* counters = nullptr, bool unlock_all = false,
               bool final_audition = false);

  // A panel went down: 0-4 on the left pad, 5-9 on the right.
  void press(int panel);
  // It came back up (the two-CD list moves on while one is held).
  void release(int panel);
  void step();
  void draw(DrawList& out) const;
  std::optional<Event> take_event();

  // The track to play after kPlayModeMusic, kPlaySelectMusic or kPreview.
  int track() const { return track_; }
  // For the tests: the music screen (or the list of two CDs) is showing.
  bool on_music_screen() const { return phase_ == Phase::kMusic; }
  // Valid after kNeedTitle and kDone.
  const StageSong& song() const { return songs_[static_cast<std::size_t>(selected_song_)]; }
  const StageTrack& song_track() const;
  // The textures of the title card: \\datas\\title\\<title>_1 to _5.
  std::vector<std::string> title_textures() const;
  // The platform loaded them.
  void title_ready(const Assets& assets);
  // The chart of the chosen song: its name plus _1, _2 or _db.
  std::string chart_name() const;
  bool song_present(int slot) const { return slot >= 0 && slot < 4 && present_[static_cast<std::size_t>(slot)]; }
  const StageSong& slot_song(int slot) const { return songs_[static_cast<std::size_t>(std::clamp(slot, 0, 3))]; }

  SoundQueue& sounds() { return sounds_; }

 private:
  void tick_seconds();
  SoundQueue sounds_;
  int ticked_seconds_ = 0;
  enum class Phase { kMode, kMusic, kWaitTitle, kTitle, kDone, kModeDone };

  struct TitleQuad {
    Texture texture;
    float x, y, w, h, u0, v0, u1, v1;
  };

  void enter_mode();
  void enter_music();
  void load_music();
  void build_song_list();
  void run_loop();
  void finish_music_frame();
  void update_mode();
  void update_music();
  void update_browse();
  void browse(int direction);
  void update_join();
  void join_pressing_players();
  void update_codes();
  void apply_code(std::size_t player, const std::string& code);
  void draw_mode(DrawList& out) const;
  void draw_music(DrawList& out) const;
  void draw_levels(DrawList& out, std::size_t slots) const;
  void draw_browse(DrawList& out) const;
  void draw_icons(DrawList& out) const;
  void draw_time(DrawList& out) const;
  bool pressed(int panel) const { return pressed_[static_cast<std::size_t>(panel)]; }
  bool held(int panel) const { return held_[static_cast<std::size_t>(panel)]; }
  int seconds_left() const;
  int font_mode() const;

  const StageConfig& config_;
  CoinBox& coins_;
  SelectSession& session_;
  // Before the players: they add to it while they are built.
  std::vector<std::string> missing_;
  BgaPlayer mode_;
  BgaPlayer music_;
  BgaPlayer cds_;
  CreditHud hud_;
  Texture digits_;

  Phase phase_ = Phase::kMode;
  std::vector<Event> events_;
  std::int64_t ticks_ = 0;
  int frames_60_ = 0;
  int t_ = 0;
  int confirm_t_ = 0;
  // 2nd mode screen: 0 first frame, 1 choosing, 2 the chosen corner leaves.
  int mode_state_ = 0;
  int mode_frame_ = 0;  // Never reset on the mode screen
  // 2nd music screen: 3 coming in, 4 choosing, 5 the chosen CD leaves, 7 choosing
  // on the two-CD list of Battle, the secret mode and EVENT.
  int music_state_ = 3;
  int time_limit_ = 0x4b0;
  // The two-CD list: where it is (two songs a step), which stage.cfg list that
  // is, and which way it last moved (1 back, 2 on, 0 settled).
  int browse_index_ = 0;
  int browse_list_ = 0;
  int browse_dir_ = 0;
  bool preview_on_ = false;
  // What the drawing of the last pass showed: the drawing moves the state on after it draws.
  int shown_state_ = 3;
  int shown_frame_ = 0;
  int shown_dir_ = 0;
  int stage_number_ = 4;
  std::array<int, 2>* counters_ = nullptr;
  // A choice of the port (the launcher's "Unlock hidden songs"): every condition that hides
  // a song counts as met. The CLEAR CONDITION counters read as full, but the saved ones
  // neither change nor grow, so turning it off leaves the machine as it was.
  bool unlock_all_ = false;
  // Also a choice of the port (the launcher's own "Final Audition" option): stage 2 of
  // SINGLE always gets HIDDEN's song in place of the 4th, without the S or A it needs.
  bool final_audition_ = false;
  std::array<bool, 4> present_{};
  bool confirming_ = false;
  int previous_ = 8;
  int selected_ = 9;
  int timer_start_ = 0;
  int last_seconds_ = 0;
  int track_ = 0;
  std::array<int, 4> slots_{};
  std::vector<StageSong> songs_;
  int selected_song_ = 0;
  std::array<bool, 10> pressed_{};
  std::array<bool, 10> held_{};
  std::array<std::string, 2> codes_;
  std::vector<TitleQuad> title_;
  int title_frames_ = 0;
};

// The tutorial shown before the first selection.
class HelpScreen {
 public:
  HelpScreen(const Bga& bga, const Assets& assets, const CoinBox& coins, int players);
  void press_center(int player);
  void step();
  void draw(DrawList& out) const;
  bool finished() const { return state_ == 2; }

  SoundQueue& sounds() { return sounds_; }

 private:
  SoundQueue sounds_;
  void run_frame();

  const CoinBox& coins_;
  // Before the player: it adds to it while it is built.
  std::vector<std::string> missing_;
  BgaPlayer bga_;
  CreditHud hud_;
  int players_ = 0;
  std::int64_t ticks_ = 0;
  int timer_ = 0;
  int frame_ = 0;
  int state_ = 0;
  float brightness_ = 1.0f;
  std::array<bool, 2> pressed_{};
};

// 2nd (after DANCE GRADE): does the credit end? letter is 1 S to 6 F per side,
// 0 where nobody played; joined holds the players of the game. It also marks the extra
// stage that an S on Double's third stage earns.
bool credit_ends(int game_mode, int stage_number, SelectSession& session, std::array<int, 2> letter, int joined,
                 int battle_stages = 2);

// The flag the chosen mode adds to the option word, and the player bits that go
// with it (EVENT on a DOUBLE page plays Double on player 1 alone).
std::uint32_t mode_flag(const SelectSession& session);
int play_players(const SelectSession& session);

// Requests everything the two screens need up front.
void request_select_assets(const Bga& mode_bga, const Bga& music_bga, const Bga& cd_bga, const Bga& help_bga, Assets& assets);

}  // namespace piu
