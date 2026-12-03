// One song being played: rules, scoring, life, endings and options.

#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <random>
#include <string>
#include <vector>

#include "core/assets.h"
#include "core/sound.h"
#include "core/bga_player.h"
#include "core/coins.h"
#include "core/credit_hud.h"
#include "core/dancer.h"
#include "core/draw_list.h"
#include "core/scene.h"
#include "core/song_data.h"

namespace piu {

inline constexpr int kPanels = 10;

// Values match the result codes of the original game.
enum class Judgment { kNone = 0, kPerfect = 1, kGreat = 2, kGood = 3, kPressMiss = 16, kLateMiss = 32 };

struct InputEvent {
  std::int64_t tick;
  int panel;
  bool down;
};

// Option word of one player, with the bit values of the original game.
namespace option_bits {
inline constexpr std::uint32_t kModeMask = 0x000f;
inline constexpr std::uint32_t kModeDouble = 4;
inline constexpr std::uint32_t kSpeedMask = 0x0070;
inline constexpr std::uint32_t kVanish = 0x0100;
inline constexpr std::uint32_t kMirror = 0x0200;
inline constexpr std::uint32_t kBattle = 0x0400;
inline constexpr std::uint32_t kCopy = 0x1000;
inline constexpr std::uint32_t kCopyReversed = 0x2000;
inline constexpr std::uint32_t kRandom = 0x4000;
inline constexpr std::uint32_t kSpecialMask = 0x7f00;
}  // namespace option_bits

// 2nd Battle: the tug of war of the two players. It belongs to the credit:
// the totals and the place of the knot carry over from one stage to the next.
struct BattleBar {
  std::array<int, 2> pulls{{50, 50}};  // This stage, from 50 each.
  std::array<int, 2> totals{};         // The stages so far.
  int knot = 500;                      // X of the knot, 300 to 700.
  // Perfect, Great, Good, Bad, Miss and Max Combo, summed over the stages.
  std::array<std::array<int, 6>, 2> counts{};
};

// 2nd: rows with steps of the last chart played, counted by 3f5ec. They live in the
// machine: the next song reads them for its danger grace row before its own chart is
// counted (3834c), so the grace comes from the song before (the demo's included).
// Each count leaves out the last row with steps, as 3f5ec does.
struct ChartCounts {
  int first_side = 0;  // Rows with steps in the chart's columns 0 to 4.
  int any = 0;         // Rows with steps anywhere.
};

struct GameOptions {
  // Speed, Vanish, Mirror and the rest, one word per player.
  std::array<std::uint32_t, 2> option_words{};
  // Seed of the Random modifier.
  std::uint32_t random_seed = 1;
  int margin = 0;
  // Stage shown at the top: 1, 2, or 3 for the final stage.
  int stage = 1;
  // Row of the original life table, 0 to 19.
  int life_level = 0;
  // A Double chart: one player uses both pads, in one centered playfield.
  bool double_play = false;
  // Replaces the BGA with the 3D flight when set.
  const Scene* flight = nullptr;
  // Where the 3D flight is. The machine sets it once at power-on, so it carries over between songs.
  int* flight_counter = nullptr;
  // 2nd: the dancer of the machine. The stage cues of every chart move its camera;
  // with show_dancer it replaces the BGA (REMIX and REMIXDB).
  Dancer* dancer = nullptr;
  bool show_dancer = false;
  // Machine difficulty setting: 0 easy, 1 normal, 2 hard.
  int machine_difficulty = 0;
  // STAGE BREAK minus one (the 1st's encoding): 0 to 4. A stage can be failed from
  // stage_break + 1 on (2nd: danger needs STAGE BREAK <= stage).
  int stage_break = 1;
  const CoinBox* coins = nullptr;
  // The machine plays by itself.
  bool demo = false;
  // Player 2 alone plays a single chart on the right pad.
  bool right_side_only = false;
  // 2nd: stages of this game (STAGE NUMBER, 3-5); `stage` equal to it is the final one.
  int stage_count = 4;
  // 2nd: BATTLE STAGE NUMBER, 1-3, the stages of Battle.
  int battle_stage_count = 2;
  // 2nd: DEBUG of the service menu: 1 prints the clock at the top left, 2 also
  // turns every row left unstepped into a Perfect.
  int debug = 0;
  // AUTO PLAY (port option, not part of the original game): the machine steps every row on
  // its exact time, always a Perfect. The player's own steps still light the pads.
  bool auto_play = false;
  // Anti screen burn (port option, not part of the original game): the life bar fill and
  // DEMO PLAY, drawn by the original on every other frame, stay on screen with the average
  // of the two frames instead of flickering at 30 Hz, which can mark some screens.
  bool steady_hud = false;
  // 2nd: the score is only drawn with GAME MODE = NORMAL.
  bool show_score = true;
  // 2nd: each life bar blinks with its own toggle. They are
  // never reset, so they carry over between songs; the machine keeps them here.
  std::array<int, 2>* life_toggles = nullptr;
  // 2nd: the Battle bar of this credit (reset on stage 1 by the game itself).
  BattleBar* battle_bar = nullptr;
  // 2nd: the row counts of the chart played before this one (see ChartCounts). Without
  // it the grace row comes from this chart's own counts.
  ChartCounts* chart_counts = nullptr;
};

// Values match the end-of-song states of the original game.
enum class LifeState : std::uint8_t { kPlaying = 0, kFailed = 1, kBelowLine = 2, kCleared = 3, kAbsent = 4 };

struct PlayerStats {
  float life = 15.0f;
  bool danger = false;
  int late_misses = 0;
  LifeState state = LifeState::kPlaying;
  int points = 0;
  int combo = 0;
  int max_combo = 0;
  int miss_run = 0;
  // Rows ended as Perfect, Great, Good, Bad and Miss, in that order.
  std::array<int, 5> tally{};
  Judgment last = Judgment::kNone;
};

// Registers every file a song needs with the asset tracker.
void request_song_assets(const Bga& bga, Assets& assets);

// One song being played: BGA, scrolling arrows, judging, effects and score.
class Game {
 public:
  Game(Chart chart, const Bga& bga, const Bga& gameview, const Assets& assets, GameOptions options);
  // Resolved layers point into bga_, which survives a move but not a copy.
  Game(const Game&) = delete;
  Game& operator=(const Game&) = delete;
  Game(Game&&) = default;
  Game& operator=(Game&&) = default;

  // Assets the song named but the platform could not supply.
  const std::vector<std::string>& missing() const { return missing_; }
  bool has_arrows() const { return has_arrows_; }

  // Events must be queued in the order they happened.
  void queue_input(InputEvent event);
  // Advances one 240 Hz step. The original's frame logic runs every 4 steps.
  void step();
  void draw(DrawList& out, double alpha) const;
  // Draws gameview.bga over another screen, as the DANCE GRADE closing does.
  void draw_overlay(DrawList& out, float time, float brightness) const;
  bool finished() const;
  // True once the original would stop the CD for the ending; read clears it.
  bool take_audio_stop();
  SoundQueue& sounds() { return sounds_; }

  int players() const { return options_.double_play ? 1 : 2; }
  bool uses_flight() const { return options_.flight != nullptr; }
  bool is_battle() const { return (options_.option_words[1] & option_bits::kBattle) != 0; }
  // Frame of gameview.bga the ending is showing, for the test suite.
  int ending_time() const { return ending_time_; }
  bool uses_player(int player) const { return uses_lane_[static_cast<std::size_t>(player)]; }
  const PlayerStats& stats(int player) const { return stats_[static_cast<std::size_t>(player)]; }
  // Final letter: 'S', 'A', 'B', 'C', 'D' or 'F'.
  char grade(int player) const;

 private:
  SoundQueue sounds_;
  // Advances once per frame drawn, as the original toggles do.
  mutable int drawn_frames_ = 0;
  struct Row {
    ChartRow chart;
    std::array<Judgment, 2> judged{};
  };

  enum class ReceptorState : std::uint8_t { kIdle = 0, kPressed = 1, kHit = 2 };

  struct ReceptorFx {
    ReceptorState state = ReceptorState::kIdle;
    int timer = 0;
  };

  using ReceptorSet = std::array<ReceptorFx, kPanels>;

  struct JudgmentFx {
    bool active = false;
    Judgment result = Judgment::kNone;
    int timer = 0;
    int combo = 0;
  };

  struct TileSetup {
    int cell_w, cell_h, tile_w, tile_h;
  };

  enum class Ending : std::uint8_t { kNone, kFail, kBelowLine, kClear };

  // 2nd chart clock, advanced once per 240 Hz step.
  struct ChartClock {
    int start = 0;           // First row, in steps after the one-second lead-in.
    float bpm = 0.0f;
    int rows_per_beat = 2;
    int ticks_per_row = 1;   // T
    std::array<int, 4> low{}, high{};  // Perfect, Great, Good, (4th) windows.
    int t = 0;
    bool started = false;
    int beat = 0;
    bool beat_changed = false;
    bool row_changed = false;
    int last_row = 0;
    int cue_row = 0;            // The row the stage cues read
    int row = 0;             // Row under the receptors
    int six = 0;             // Six steps per beat, for the arrow animation
    int judge_row = 0;       // Row at t + T/2
    int counter = 0;         // Steps since the judge row changed
    bool open = false;
  };

  void resolve_hud(const Assets& assets);
  void setup_clock();
  void update_clock();
  void judge_lane(int lane);
  void autoplay_lane(int lane);
  void auto_perfect_lane(int lane);
  Row* row_at(int index);
  void apply_input();
  void run_frame();
  void update_battle_bar();
  void award(int lane, Judgment result, std::uint16_t mask);
  int columns() const { return options_.double_play ? 10 : 5; }
  float column_x(int lane, int column) const;
  void update_life(int lane, Judgment result);
  void update_end_states();
  void update_ending();
  LifeState lane_state(std::size_t lane) const;
  void draw_bga(DrawList& out, double seconds) const;
  void draw_life_bar(DrawList& out, int lane) const;
  void draw_icons(DrawList& out, int lane) const;
  void draw_stage(DrawList& out) const;
  void draw_battle_bar(DrawList& out) const;
  void draw_credits(DrawList& out) const;
  void draw_demo_label(DrawList& out) const;
  void draw_sprite_at(DrawList& out, int id, float x, float y) const;
  void draw_receptors(DrawList& out) const;
  void draw_arrows(DrawList& out, double seconds) const;
  void draw_judgment(DrawList& out, int lane) const;
  void draw_score(DrawList& out, int lane) const;
  void draw_arrow_tile(DrawList& out, int sheet, int frame, float x, float y, float w, float h, int turn,
                       float alpha = 1.0f) const;
  void apply_modifiers();
  void draw_sprite(DrawList& out, int id, float scale, float offset_y, Color color) const;
  struct ResolvedQuad {
    Texture texture;
    float x, y, w, h, u0, v0, u1, v1;
  };

  const ResolvedQuad* hud_sprite(int id) const;

  Chart chart_;
  Bga bga_;
  Bga gameview_;
  GameOptions options_;
  std::vector<Row> rows_;
  BgaPlayer layers_;
  BgaPlayer gameview_layers_;
  CreditHud credit_hud_;
  std::mt19937 random_;
  std::vector<std::string> missing_;
  std::array<Texture, 8> arrow_textures_{};
  bool has_arrows_ = false;
  std::array<bool, 2> uses_lane_{};
  // 2nd Battle: both play player 1's steps and pull the bar (see BattleBar).
  bool battle_ = false;
  BattleBar own_battle_bar_;
  BattleBar& battle_bar() { return options_.battle_bar != nullptr ? *options_.battle_bar : own_battle_bar_; }
  const BattleBar& battle_bar() const { return options_.battle_bar != nullptr ? *options_.battle_bar : own_battle_bar_; }
  // The bar is drawn with the knot of the frame before, then the knot moves.
  int knot_drawn_ = 500;
  Texture white_;
  std::array<int, 2> lane_rows_{};
  std::array<double, 2> pixels_per_second_{};
  std::vector<ResolvedQuad> hud_quads_;
  Texture combo_digits_;
  Texture score_digits_;

  std::deque<InputEvent> pending_;
  std::array<ReceptorSet, 2> receptors_{};
  std::array<ReceptorSet, 2> drawn_receptors_{};
  std::array<JudgmentFx, 2> judgment_{};
  std::array<JudgmentFx, 2> drawn_judgment_{};
  int own_flight_counter_ = 0;
  int& flight_counter() { return options_.flight_counter != nullptr ? *options_.flight_counter : own_flight_counter_; }
  int flight_counter() const { return options_.flight_counter != nullptr ? *options_.flight_counter : own_flight_counter_; }
  int danger_frames_ = 0;
  int grace_rows_ = 0;
  int flicker_frame_ = 0;
  Ending ending_ = Ending::kNone;
  int ending_phase_ = 0;
  int ending_counter_ = 0;
  int ending_time_ = 0;
  float ending_brightness_ = 1.0f;
  bool hide_playfield_ = false;
  // 2nd: the stage lights of the dancer and their toggle.
  DancerLights lights_;
  bool light_toggle_ = false;
  void update_stage_cues();
  bool blackout_ = false;
  bool ended_ = false;
  bool audio_stop_ = false;
  int beat_number_ = 0;
  int beat_flash_ = 0;
  std::int64_t tick_ = 0;
  std::array<PlayerStats, 2> stats_{};

  // 2nd clock and judging state.
  ChartClock clock_;
  int offset_ticks_ = 0;
  std::array<int, 2> spacing_{};             // Pixels per row
  std::vector<int> row_index_;               // chart row number -> position in rows_
  std::array<std::uint16_t, 2> pad_mask_{};
  std::array<bool, 2> locked_{};             // One judgment per row
  std::array<int, 2> last_judged_{{-1, -1}};
  std::array<int, 2> previous_row_{};
  int last_step_row_index_ = 0;              // last row with a step
  int first_step_row_ = 0;                   // First row with a step
  mutable std::array<int, 2> own_life_toggles_{};
  std::array<int, 2>& life_toggles() const {
    return options_.life_toggles != nullptr ? *options_.life_toggles : own_life_toggles_;
  }
};

}  // namespace piu
