// Gameplay: judging steps, life and score, Battle, modifiers, endings and drawing.

#include "core/game.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <random>
#include <set>
#include <string>
#include <utility>

#include "core/clock.h"

namespace piu {
namespace {

// Gameplay values of the original game.
constexpr float kArrowSize = 69.0f;
constexpr int kCell = 70;
constexpr int kGrid = 3;
constexpr double kHitY = 35.0;
constexpr float kReceptorY = 32.0f;
constexpr double kBaseSpacing = 30.0;
constexpr double kBgaTicksPerSecond = 60.0;
constexpr double kPi = 3.14159265358979323846;

constexpr std::array<std::array<float, 5>, 2> kColumnX = {{{32, 80, 128, 176, 224}, {352, 400, 448, 496, 544}}};
constexpr std::array<float, 10> kDoubleColumnX = {80, 128, 176, 224, 272, 320, 368, 416, 464, 512};
constexpr std::array<int, 5> kTurn = {1, 0, 0, 3, 2};
constexpr std::array<std::array<int, 6>, 5> kFrame = {{{8, 0, 1, 0, 6, 7},
                                                       {3, 4, 5, 0, 1, 2},
                                                       {6, 7, 8, 3, 4, 5},
                                                       {3, 4, 5, 0, 1, 2},
                                                       {8, 0, 1, 0, 6, 7}}};
constexpr std::array<std::array<int, 6>, 5> kSheet = {{{2, 3, 3, 2, 2, 2},
                                                       {2, 2, 2, 2, 2, 2},
                                                       {4, 4, 4, 4, 4, 4},
                                                       {2, 2, 2, 2, 2, 2},
                                                       {2, 3, 3, 2, 2, 2}}};
constexpr std::array<std::pair<int, const char*>, 6> kArrowFiles = {
    {{2, "arrow01"}, {3, "arrow02"}, {4, "arrow03"}, {5, "arrow04"}, {6, "arrow05"}, {7, "arrow06"}}};

// Frame logic and animation counters run at this many steps per update.
constexpr int kStepsPerFrame = 4;
constexpr int kBeatFlashTicks = 24;
constexpr int kReceptorFxFrames = 16;
constexpr int kJudgmentFrames = 40;

constexpr std::array<int, 5> kReceptorBaseFrame = {2, 2, 6, 2, 2};
constexpr std::array<int, 5> kReceptorSheet = {3, 3, 7, 3, 3};
constexpr std::array<int, 5> kReceptorDrawOrder = {2, 0, 1, 4, 3};
constexpr float kReceptorBaseSize = 69.0f;

// Receptor scale per animation frame, for a press and for a hit.
constexpr std::array<float, 16> kPressScale = {
    0.935714f, 0.785714f, 0.721429f, 0.742857f, 0.764286f, 0.785714f, 0.807143f, 0.828571f,
    0.850000f, 0.871429f, 0.892857f, 0.914286f, 0.935714f, 0.957143f, 0.978571f, 1.000000f};
constexpr std::array<float, 16> kHitScale = {
    1.064286f, 1.214286f, 1.278571f, 1.257143f, 1.235714f, 1.214286f, 1.192857f, 1.171429f,
    1.150000f, 1.128571f, 1.107143f, 1.085714f, 1.064286f, 1.042857f, 1.021429f, 1.000000f};

// Effect tiles per frame, for a press and for a hit.
constexpr std::array<int, 16> kPressFxFrame = {4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 0, 0, 1, 1, 2, 2};
constexpr std::array<int, 16> kPressFxFrameCenter = {0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7};
constexpr std::array<int, 16> kPressFxSheet = {3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4};
constexpr std::array<int, 16> kPressFxSheetCenter = {5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5};
constexpr std::array<int, 16> kHitFxFrame = {8, 8, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6};
constexpr std::array<int, 16> kHitFxFrameCenter = {7, 7, 8, 8, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5};
constexpr std::array<int, 16> kHitFxSheet = {5, 5, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6};
constexpr std::array<int, 16> kHitFxSheetCenter = {6, 6, 6, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7};

// Judgment text scale per frame. Bad and Miss bounce.
constexpr std::array<float, 20> kTextGrowScale = {2.000000f, 1.866667f, 1.733333f, 1.600000f, 1.466667f, 1.333333f,
                                                  1.200000f, 1.066667f, 1.000000f, 1.000000f, 1.000000f, 1.000000f,
                                                  1.000000f, 1.000000f, 1.000000f, 1.000000f, 1.000000f, 1.000000f,
                                                  1.000000f, 1.000000f};
constexpr std::array<float, 20> kTextBounceScale = {1.600000f, 1.466667f, 1.322222f, 1.222222f, 1.111111f, 1.000000f,
                                                    0.800000f, 0.666667f, 0.600000f, 0.700000f, 0.900000f, 1.200000f,
                                                    0.950000f, 1.100000f, 1.000000f, 1.000000f, 1.000000f, 1.000000f,
                                                    1.000000f, 1.000000f};

// 2nd GAMESCR.SPR: Perfect sprite (Great, Good, Bad, Miss follow
// downwards), COMBO label and SCORE label.
constexpr int kTextSpritePlayer1 = 0x33;
constexpr int kTextSpritePlayer2 = 0x2e;
constexpr int kTextSpriteDouble = 0x29;
constexpr int kComboLabelPlayer1 = 0x24;
constexpr int kComboLabelPlayer2 = 0x23;
constexpr int kComboLabelDouble = 0x22;
constexpr int kScoreLabelPlayer1 = 0x35;
constexpr int kScoreLabelPlayer2 = 0x34;
constexpr int kHudSpriteCount = 115;  // 2nd: GAMESCR.SPR has 115 pieces.
constexpr float kComboDigitX1 = 0x56;
constexpr float kComboDigitX2 = 0x196;
constexpr float kComboDigitXDouble = 0xf6;
constexpr float kComboDigitStep = 0x2d;
constexpr float kScoreDigitX1 = 0x18;
constexpr float kScoreDigitX2 = 0x1b0;
constexpr float kScoreDigitY = 0x1a4;
constexpr float kScoreDigitStep = 0x19;

// 2nd: stage n of a longer game is piece 0x16 - (n - 1); the last one, 0x11.
constexpr int kStageFirstSprite = 0x16;
constexpr int kFinalStageSprite = 0x11;
// DEFAULT SETTING and the EEPROM load force these: REMIX and DOUBLE.
constexpr int kRemixStages = 2;
constexpr int kDoubleStages = 3;
constexpr int kAutoplayGoodPercent = 30;
constexpr double kDemoSeconds = 51.0;
constexpr double kVanishStartY = 0xe4;
constexpr float kVanishFade = 0.01f;
// 2nd: where the modifier icons and the life bars go.
constexpr std::array<float, 2> kIconX = {4.0f, 0x258};
constexpr float kIconStartY = 0x6e;
constexpr float kIconStepY = 0x28;
constexpr int kLifeBaseSprite[2] = {0x4a, 0x49};
constexpr int kLifeFillSprite[2] = {0x48, 0x47};

struct LifeRow {
  float combo, perfect, great, good, bad, miss, run, minimum;
};

// 2nd: one row per life level.
constexpr std::array<LifeRow, 20> kLifeTable = {{
    {0.35f, 0.3f, 0.2f, 0.0f, -3.15f, -6.5f, -2.2f, -5.0f},
    {0.25f, 0.2f, 0.1f, 0.0f, -2.2f, -6.0f, -2.25f, -5.0f},
    {0.22f, 0.2f, 0.2f, 0.0f, -2.3f, -6.3f, -2.3f, -6.0f},
    {0.2f, 0.3f, 0.2f, 0.0f, -2.5f, -6.6f, -2.35f, -6.0f},
    {0.2f, 0.3f, 0.2f, 0.0f, -3.0f, -7.0f, -2.4f, -7.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -3.5f, -7.5f, -2.42f, -7.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -3.5f, -8.0f, -2.43f, -7.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -4.0f, -8.0f, -2.6f, -8.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -4.0f, -9.0f, -2.65f, -8.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -4.0f, -9.0f, -2.7f, -8.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -4.0f, -9.0f, -2.75f, -8.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -4.0f, -9.0f, -2.8f, -8.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -4.0f, -9.0f, -2.84f, -8.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -4.0f, -9.0f, -2.86f, -8.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -4.0f, -9.0f, -2.9f, -8.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -4.0f, -9.0f, -2.91f, -8.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -4.0f, -9.0f, -2.92f, -8.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -4.0f, -9.0f, -2.93f, -8.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -4.0f, -9.0f, -2.94f, -8.0f},
    {0.2f, 0.4f, 0.3f, 0.0f, -4.0f, -9.0f, -2.95f, -8.0f},
}};

// Window percentages by DIFFICULTY.
constexpr std::array<std::array<float, 4>, 3> kWindowPercent = {{{40.0f, 85.0f, 90.0f, 95.0f},
                                                                 {30.0f, 80.0f, 85.0f, 95.0f},
                                                                 {20.0f, 70.0f, 80.0f, 95.0f}}};
constexpr int kLeadInTicks = 240;   // The clock runs one second behind the timer.
constexpr int kBeatUnits = 14400;   // (ticks x BPM) units per beat.
constexpr int kBaseRowSpacing = 15; // Pixels per row at 1x.
constexpr int kAutoplayFirst = 2;   // The demo steps in this part of the window.
constexpr int kAutoplayLast = 16;
constexpr int kEndRowsAfterLast = 5;
constexpr int kFailEndingHide = 0x52; // (the 1st: 0x5a)

std::string zero_padded(int value, std::size_t width) {
  std::string text = std::to_string(value);
  if (text.size() < width) text.insert(0, width - text.size(), '0');
  return text;
}

// Texture coordinates of a corner of the unit quad, turned by 90 degree steps.

}  // namespace


void request_song_assets(const Bga& bga, Assets& assets) {
  for (const auto& [sheet, file] : kArrowFiles) {
    (void)sheet;
    assets.request_texture(file);
  }
  assets.request_sprite("gamescr.spr");
  assets.request_texture("level");
  assets.request_texture("dec2");
  assets.request_texture("dec4");
  // The Battle bar is drawn without a texture.
  assets.request_texture("white");
  request_bga_assets(bga, assets);
}

Game::Game(Chart chart, const Bga& bga, const Bga& gameview, const Assets& assets, GameOptions options)
    : chart_(std::move(chart)), bga_(bga), gameview_(gameview), options_(options) {
  options_.stage = std::clamp(options_.stage, 1, 5);
  options_.life_level = std::clamp(options_.life_level, 0, 19);
  options_.margin = std::clamp(options_.margin, 0, 5);
  // 2nd: STAGE BREAK goes from 1 to STAGE NUMBER (5 at most); kept here minus one.
  options_.stage_break = std::clamp(options_.stage_break, 0, 4);
  random_.seed(options_.random_seed);
  // 2nd: in Battle each player keeps their own options.
  battle_ = is_battle();
  {
    // Every song starts the pulls at 50 each; the first stage also clears the
    // totals and puts the knot back in the middle.
    BattleBar& bar = battle_bar();
    if (options_.stage <= 1) bar = BattleBar{};
    bar.pulls = {50, 50};
    knot_drawn_ = bar.knot;
  }
  for (std::size_t lane = 0; lane < 2; ++lane) {
    const int speed = static_cast<int>((options_.option_words[lane] & option_bits::kSpeedMask) >> 4) + 1;
    pixels_per_second_[lane] = kBaseSpacing * speed / chart_.row_seconds;
  }

  // 38534: with both players in (player 2's word carries them, +0x12f in the original), a
  // copy sends player 1's steps to player 2 before each side's rows are counted. Two
  // players with a copy play the _1 chart, which only has player 1's steps.
  const std::uint32_t tricks = options_.option_words[0] | options_.option_words[1];
  const bool both_in = (options_.option_words[1] & 3u) == 3u;
  const bool copy_reversed = both_in && (tricks & option_bits::kCopyReversed) != 0;
  const bool copy = both_in && !copy_reversed && (tricks & option_bits::kCopy) != 0;

  rows_.reserve(chart_.rows.size());
  for (ChartRow row : chart_.rows) {
    if (options_.double_play) {
      row.mask = {static_cast<std::uint16_t>(row.mask[0] | (row.mask[1] << 5)), 0};
    } else if (options_.right_side_only) {
      row.mask = {0, row.mask[0]};
    } else if (battle_) {
      // In Battle player 2 plays player 1's steps.
      row.mask[1] = row.mask[0];
    } else if (copy_reversed) {
      // 3ff04: column c of player 1 goes to column 4 - c of player 2.
      std::uint16_t reversed = 0;
      for (int c = 0; c < 5; ++c) reversed = static_cast<std::uint16_t>(reversed | (((row.mask[0] >> c) & 1u) << (4 - c)));
      row.mask[1] = reversed;
    } else if (copy) {
      // 3feb4: player 2 gets player 1's steps.
      row.mask[1] = row.mask[0];
    }
    rows_.push_back({row, {}});
    for (std::size_t lane = 0; lane < 2; ++lane) {
      if (row.mask[lane] != 0) uses_lane_[lane] = true;
    }
  }

  apply_modifiers();

  // 3f5ec, after the copies and modifiers: rows with steps on each side and anywhere,
  // from row 0 up to the last row with steps, which is left out.
  int last_with_steps = -1;
  for (const Row& row : rows_) {
    if ((row.chart.mask[0] | row.chart.mask[1]) != 0) last_with_steps = std::max(last_with_steps, row.chart.index);
  }
  ChartCounts counts;
  for (const Row& row : rows_) {
    if (row.chart.index >= last_with_steps) continue;
    const std::uint16_t a = row.chart.mask[0], b = row.chart.mask[1];
    for (std::size_t lane = 0; lane < 2; ++lane) {
      if (row.chart.mask[lane] != 0) ++lane_rows_[lane];
    }
    // The chart's columns 0 to 4: player 1, the left pad in Double, and the steps that
    // player 2 plays alone.
    const std::uint16_t first = options_.double_play ? (a & 0x1f) : options_.right_side_only ? b : a;
    if (first != 0) ++counts.first_side;
    if ((a | b) != 0) ++counts.any;
  }

  has_arrows_ = true;
  for (const auto& [sheet, file] : kArrowFiles) {
    if (const Texture* texture = assets.texture(file)) {
      arrow_textures_[static_cast<std::size_t>(sheet)] = *texture;
    } else {
      has_arrows_ = false;
      missing_.emplace_back(file);
    }
  }
  layers_ = BgaPlayer(bga_, assets, missing_);
  gameview_layers_ = BgaPlayer(gameview_, assets, missing_);
  credit_hud_ = CreditHud(assets);
  resolve_hud(assets);

  // Player 2's state starts absent when nobody plays that side.
  for (std::size_t lane = 0; lane < 2; ++lane) {
    if (!uses_lane_[lane]) stats_[lane].state = LifeState::kAbsent;
  }
  // 2nd: danger is allowed after this many rows, by DIFFICULTY; REMIX (0x800) allows it
  // earlier. 3834c reads the counts right after loading the chart and before 3f5ec counts
  // it, so they are the previous chart's: one player uses the columns 0 to 4, two
  // players and Double every row.
  const bool single = options_.double_play ? false : !(uses_lane_[0] && uses_lane_[1]);
  const ChartCounts before = options_.chart_counts != nullptr ? *options_.chart_counts : counts;
  const int total_rows = single ? before.first_side : before.any;
  if (options_.chart_counts != nullptr) *options_.chart_counts = counts;
  // 2nd: REMIX is the 0x800 flag of the option word (REMIXDB carries it too).
  const bool remix = options_.flight != nullptr || (options_.option_words[1] & 0x800) != 0;
  switch (options_.machine_difficulty) {
    case 0: grace_rows_ = remix ? total_rows / 2 : total_rows * 3 / 5; break;
    case 1: grace_rows_ = remix ? total_rows / 3 : total_rows / 2; break;
    default: grace_rows_ = remix ? total_rows / 5 : 0; break;
  }
  setup_clock();
}

void Game::setup_clock() {
  // Times are 240 Hz steps; rows are chart row numbers.
  ChartClock& c = clock_;
  c.rows_per_beat = std::max(1, chart_.rows_per_beat);
  c.bpm = chart_.bpm > 0.0f ? chart_.bpm
                            : static_cast<float>(60.0 / (std::max(1e-6, chart_.row_seconds) * c.rows_per_beat));
  // (Strt - 100) x 240 x 0.01, with the single-precision 0.01. The original rounds every
  // one of these results toward zero (102428 sets the x87 to chop before each fistp).
  c.start = static_cast<int>(std::trunc(static_cast<double>((chart_.strt - 100) * 240) * static_cast<double>(0.01f)));
  // The extractor's measured delay of this engine's audio, kept as whole steps.
  offset_ticks_ = static_cast<int>(std::lround((chart_.first_row_s - chart_.strt / 100.0) * FixedClock::kHz));
  const double beat_ticks = 240.0 / (static_cast<double>(c.bpm) * static_cast<double>(1.0f / 60.0f));
  c.ticks_per_row = std::max(1, static_cast<int>(std::trunc(beat_ticks / c.rows_per_beat)));
  const int half = c.ticks_per_row / 2;
  const auto& percent = kWindowPercent[static_cast<std::size_t>(std::clamp(options_.machine_difficulty, 0, 2))];
  for (std::size_t i = 0; i < 4; ++i) {
    const int width = static_cast<int>(std::trunc(c.ticks_per_row * static_cast<double>(percent[i]) *
                                                  static_cast<double>(0.005f)));
    c.low[i] = half - width;
    c.high[i] = half + width;
  }
  // 15 pixels per row, x2, x4 or x8 with the speed codes; twice that for
  // charts with 2 rows per beat, so a beat is as long on screen either way.
  for (std::size_t lane = 0; lane < 2; ++lane) {
    const std::uint32_t speed = options_.option_words[lane] & option_bits::kSpeedMask;
    int spacing = kBaseRowSpacing;
    if (speed == 0x10) spacing = 30;
    else if (speed == 0x20) spacing = 60;
    else if (speed == 0x40) spacing = 120;
    if (c.rows_per_beat == 2) spacing *= 2;
    spacing_[lane] = spacing;
  }
  last_step_row_index_ = 0;
  for (const Row& row : rows_) last_step_row_index_ = std::max(last_step_row_index_, row.chart.index);
  first_step_row_ = -1;
  for (const Row& row : rows_) {
    if ((row.chart.mask[0] | row.chart.mask[1]) != 0) {
      first_step_row_ = first_step_row_ < 0 ? row.chart.index : std::min(first_step_row_, row.chart.index);
    }
  }
  if (first_step_row_ < 0) first_step_row_ = 0;
  row_index_.assign(static_cast<std::size_t>(last_step_row_index_ + 1), -1);
  for (std::size_t i = 0; i < rows_.size(); ++i) {
    const int index = rows_[i].chart.index;
    if (index >= 0 && index <= last_step_row_index_) row_index_[static_cast<std::size_t>(index)] = static_cast<int>(i);
  }
}

Game::Row* Game::row_at(int index) {
  if (index < 0 || index >= static_cast<int>(row_index_.size())) return nullptr;
  const int position = row_index_[static_cast<std::size_t>(index)];
  return position < 0 ? nullptr : &rows_[static_cast<std::size_t>(position)];
}

void Game::update_clock() {
  // B = (t - start) x BPM, rounded toward zero: 14400 units per beat.
  ChartClock& c = clock_;
  c.t = static_cast<int>(tick_) - kLeadInTicks - offset_ticks_;
  const auto units = [&](int ticks) {
    return static_cast<long long>(std::trunc(static_cast<double>(ticks) * static_cast<double>(c.bpm)));
  };
  const long long b = units(c.t - c.start);
  if (c.t >= c.start && !c.started) {
    // 404fc: the first step the chart has started opens the window of the judge row
    // (29e3f4, cleared with the clock by 3f758 each time a chart loads), so row 0, which
    // never "changes", can be stepped on, from its own time on.
    c.started = true;
    c.open = true;
  }
  const int beat = static_cast<int>(b / kBeatUnits);
  c.beat_changed = beat != c.beat;
  c.beat = beat;
  c.row = static_cast<int>(b * c.rows_per_beat / kBeatUnits);
  // A flag marks the step the row changes; once the chart has started, the cue row follows it.
  c.row_changed = c.row != c.last_row;
  if (c.row_changed) {
    if (c.started) c.cue_row = c.row;
    c.last_row = c.row;
  }
  c.six = static_cast<int>(b * 6 / kBeatUnits);
  const int judge_t = c.t + c.ticks_per_row / 2;
  const int judge_row = judge_t >= c.start ? static_cast<int>(units(judge_t - c.start) * c.rows_per_beat / kBeatUnits) : 0;
  if (judge_row != c.judge_row) {
    c.judge_row = judge_row;
    c.counter = 1;
    c.open = true;
  } else if (c.open) {
    if (++c.counter >= c.ticks_per_row) {
      c.counter = 0;
      c.open = false;
    }
  }
}

void Game::judge_lane(int lane) {
  // Judging for player 1, player 2 and Double.
  const auto l = static_cast<std::size_t>(lane);
  const int row_number = clock_.judge_row;
  Row* row = row_at(row_number);
  const std::uint16_t mask = row != nullptr && row->judged[l] == Judgment::kNone ? row->chart.mask[l] : 0;
  if (clock_.open) {
    const int counter = clock_.counter;
    if (last_judged_[l] != row_number && (row == nullptr || row->judged[l] == Judgment::kNone)) locked_[l] = false;
    if (mask != 0 && (pad_mask_[l] & mask) == mask && !locked_[l]) {
      last_judged_[l] = row_number;
      locked_[l] = true;
      const auto inside = [&](std::size_t window) { return counter >= clock_.low[window] && counter <= clock_.high[window]; };
      const Judgment result = inside(0)   ? Judgment::kPerfect
                              : inside(1) ? Judgment::kGreat
                              : inside(2) ? Judgment::kGood
                                          : Judgment::kPressMiss;
      row->judged[l] = result;
      award(lane, result, mask);
    }
  }
  // The row before the judge row was left without a press: Miss.
  if (row_number != previous_row_[l]) {
    if (Row* previous = row_at(previous_row_[l]);
        previous != nullptr && previous->chart.mask[l] != 0 && previous->judged[l] == Judgment::kNone) {
      // DEBUG = Print & Auto Perfect: the Miss becomes a Perfect.
      const Judgment result = options_.debug == 2 ? Judgment::kPerfect : Judgment::kLateMiss;
      previous->judged[l] = result;
      award(lane, result, previous->chart.mask[l]);
    }
    previous_row_[l] = row_number;
  }
}

void Game::autoplay_lane(int lane) {
  // The demo steps on every row 2 to 16 steps after its window
  // opens. rand() % 100 above 30 is a Perfect; the Great branch (above 60) is
  // inside it and never runs, so the rest are Good. The demo never misses.
  const auto l = static_cast<std::size_t>(lane);
  const int row_number = clock_.judge_row;
  Row* row = row_at(row_number);
  const std::uint16_t mask = row != nullptr && row->judged[l] == Judgment::kNone ? row->chart.mask[l] : 0;
  if (!clock_.open) return;
  if (last_judged_[l] != row_number && (row == nullptr || row->judged[l] == Judgment::kNone)) locked_[l] = false;
  if (mask == 0 || locked_[l] || clock_.counter < kAutoplayFirst || clock_.counter > kAutoplayLast) return;
  locked_[l] = true;
  last_judged_[l] = row_number;
  const Judgment result = random_() % 100 > kAutoplayGoodPercent ? Judgment::kPerfect : Judgment::kGood;
  row->judged[l] = result;
  award(lane, result, mask);
}

void Game::auto_perfect_lane(int lane) {
  // AUTO PLAY (port): like the demo's autoplay_lane, but on the row's own time (counter
  // T/2 + 1: the window opens when t + T/2 reaches the row, see update_clock) and always
  // a Perfect.
  const auto l = static_cast<std::size_t>(lane);
  const int row_number = clock_.judge_row;
  Row* row = row_at(row_number);
  const std::uint16_t mask = row != nullptr && row->judged[l] == Judgment::kNone ? row->chart.mask[l] : 0;
  if (!clock_.open) return;
  if (last_judged_[l] != row_number && (row == nullptr || row->judged[l] == Judgment::kNone)) locked_[l] = false;
  const int on_time = std::clamp(clock_.ticks_per_row / 2 + 1, clock_.low[0], clock_.high[0]);
  if (mask == 0 || locked_[l] || clock_.counter < on_time) return;
  locked_[l] = true;
  last_judged_[l] = row_number;
  row->judged[l] = Judgment::kPerfect;
  award(lane, Judgment::kPerfect, mask);
}

void Game::apply_modifiers() {
  // The chart changes in this order: copy (already applied), Random, then Mirror.
  const auto column = [](std::uint16_t mask, int c) { return (mask >> c) & 1; };
  // The copies were applied when the rows were read.
  const std::uint32_t p1 = options_.option_words[0];
  const std::uint32_t p2 = options_.option_words[1];
  std::mt19937 random(options_.random_seed);

  // Each arrow lands on the left half or the right half.
  const auto shuffle = [&](std::uint16_t five) {
    int notes = 0;
    for (int c = 0; c < 5; ++c) notes += column(five, c);
    std::uint16_t out = 0;
    for (int i = 0; i < notes; ++i) {
      const bool even = random() % 2 == 0;
      const bool right = even ? i == 0 : i != 0;
      const int c = right ? 3 + static_cast<int>(random() % 2) : static_cast<int>(random() % 3);
      out = static_cast<std::uint16_t>(out | (1u << c));
    }
    return out;
  };

  for (Row& row : rows_) {
    auto m = static_cast<std::uint16_t>(options_.double_play ? row.chart.mask[0]
                                                             : row.chart.mask[0] | (row.chart.mask[1] << 5));
    if ((p1 & option_bits::kRandom) && (m & 0x1f)) {
      m = static_cast<std::uint16_t>((m & 0x3e0) | shuffle(m & 0x1f));
    }
    if ((p2 & option_bits::kRandom) && (m & 0x3e0)) {
      m = static_cast<std::uint16_t>((m & 0x1f) | (shuffle(static_cast<std::uint16_t>(m >> 5)) << 5));
    }

    // Mirror only applies when it is the only special option selected.
    const auto swap_columns = [&](int a, int b) {
      const int bit_a = column(m, a);
      const int bit_b = column(m, b);
      if (bit_a != bit_b) m = static_cast<std::uint16_t>(m ^ (1u << a) ^ (1u << b));
    };
    if ((p1 & option_bits::kSpecialMask) == option_bits::kMirror &&
        (p1 & option_bits::kModeMask) != option_bits::kModeDouble) {
      swap_columns(0, 3);
      swap_columns(1, 4);
    }
    if ((p2 & option_bits::kSpecialMask) == option_bits::kMirror) {
      if ((p1 & option_bits::kModeMask) == option_bits::kModeDouble ||
          (p2 & option_bits::kModeMask) == option_bits::kModeDouble) {
        for (int c = 0; c < 5; ++c) swap_columns(c, 9 - c);
      } else {
        swap_columns(5, 8);
        swap_columns(6, 9);
      }
    }

    // Last, in Double (and REMIXDB) when either player carries 0x80: each step
    // also appears turned 180 degrees, 0->8, 1->9, 2->7, 3->5, 4->6, 5->3, 6->4, 7->2,
    // 8->0, 9->1. Read literally: it only writes the new steps and never clears the old
    // ones, so the row keeps both.
    if (options_.double_play && ((p1 | p2) & 0x80)) {
      static constexpr std::array<int, 10> kTurned = {8, 9, 7, 5, 6, 3, 4, 2, 0, 1};
      std::uint16_t turned = m;
      for (int c = 0; c < 10; ++c) {
        if (column(m, c)) turned = static_cast<std::uint16_t>(turned | (1u << kTurned[static_cast<std::size_t>(c)]));
      }
      m = turned;
    }

    if (options_.double_play) {
      row.chart.mask = {m, 0};
    } else {
      row.chart.mask = {static_cast<std::uint16_t>(m & 0x1f), static_cast<std::uint16_t>(m >> 5)};
    }
  }
}

void Game::resolve_hud(const Assets& assets) {
  if (const Texture* texture = assets.texture("dec4")) combo_digits_ = *texture;
  if (const Texture* texture = assets.texture("dec2")) score_digits_ = *texture;
  if (const Texture* texture = assets.texture("white")) white_ = *texture;
  if (!combo_digits_.valid()) missing_.emplace_back("dec4");
  if (!score_digits_.valid()) missing_.emplace_back("dec2");

  const Sprite* sprite = assets.sprite("gamescr.spr");
  if (sprite == nullptr) {
    missing_.emplace_back("gamescr.spr");
    return;
  }
  const std::size_t count = std::min(sprite->quads.size(), static_cast<std::size_t>(kHudSpriteCount));
  for (std::size_t i = 0; i < count; ++i) {
    const SpriteQuad& quad = sprite->quads[i];
    const Texture* texture = assets.texture(quad.texture);
    hud_quads_.push_back({texture != nullptr ? *texture : Texture{}, quad.x, quad.y, quad.w, quad.h,
                          quad.u0, quad.v0, quad.u1, quad.v1});
  }
}

void Game::queue_input(InputEvent event) {
  // Nobody plays the demo.
  if (options_.demo) return;
  if (event.panel >= 0 && event.panel < kPanels) pending_.push_back(event);
}

void Game::apply_input() {
  while (!pending_.empty() && pending_.front().tick <= tick_) {
    const InputEvent event = pending_.front();
    pending_.pop_front();
    if (!event.down) continue;
    // The original reports each press once and ignores how long it is held.
    const std::size_t lane = options_.double_play ? 0 : static_cast<std::size_t>(event.panel / 5);
    const int column = options_.double_play ? event.panel : event.panel % 5;
    // 2nd: the press joins the mask and lights its receptor,
    // unless a Perfect or Great is already showing there.
    pad_mask_[lane] = static_cast<std::uint16_t>(pad_mask_[lane] | (1u << column));
    ReceptorFx& fx = receptors_[lane][static_cast<std::size_t>(column)];
    if (fx.state != ReceptorState::kHit) fx = {ReceptorState::kPressed, 0};
  }
}

void Game::award(int lane, Judgment result, std::uint16_t mask) {
  // 2nd: points and life for the result, then the combo and miss-run extras.
  const auto l = static_cast<std::size_t>(lane);
  PlayerStats& stats = stats_[l];
  const LifeRow& life = kLifeTable[static_cast<std::size_t>(options_.life_level)];
  stats.last = result;
  judgment_[l] = {true, result, 0, 0};
  switch (result) {
    case Judgment::kPerfect:
    case Judgment::kGreat:
      ++stats.combo;
      stats.miss_run = 0;
      stats.points += result == Judgment::kPerfect ? 1000 : 500;
      stats.life += result == Judgment::kPerfect ? life.perfect : life.great;
      ++stats.tally[result == Judgment::kPerfect ? 0 : 1];
      // Perfect and Great light the receptors of the row.
      for (std::size_t column = 0; column < kPanels; ++column) {
        if ((mask >> column) & 1) receptors_[l][column] = {ReceptorState::kHit, 0};
      }
      break;
    case Judgment::kGood:
      stats.points += 100;
      stats.life += life.good;
      stats.combo = 0;
      stats.miss_run = 0;
      ++stats.tally[2];
      break;
    case Judgment::kPressMiss:  // Bad
      stats.points -= 700;
      stats.life += life.bad;
      stats.combo = 0;
      ++stats.miss_run;
      ++stats.tally[3];
      break;
    case Judgment::kLateMiss:  // Miss
      stats.points -= 1500;
      stats.life += life.miss;
      stats.combo = 0;
      ++stats.miss_run;
      ++stats.late_misses;
      ++stats.tally[4];
      break;
    case Judgment::kNone: return;
  }
  stats.max_combo = std::max(stats.max_combo, stats.combo);
  if (stats.combo >= 4) {
    stats.points += 1000;
    stats.life += life.combo;
  }
  if (battle_) {
    // The pull of each result (Perfect 20, Great 15, Good 10, Bad 5, Miss 0),
    // and 10 more with a combo of 4 or more.
    int pull = 0;
    switch (result) {
      case Judgment::kPerfect: pull = 20; break;
      case Judgment::kGreat: pull = 15; break;
      case Judgment::kGood: pull = 10; break;
      case Judgment::kPressMiss: pull = 5; break;
      default: break;
    }
    if (stats.combo >= 4) pull += 10;
    battle_bar().pulls[l] += pull;
  }
  if (stats.miss_run >= 4) {
    stats.points -= 1000;
    stats.life += static_cast<float>(stats.miss_run) * life.run;
  }
  stats.points = std::max(0, stats.points);
  update_life(lane, result);
}

void Game::update_life(int lane, Judgment result) {
  // End: danger and failure.
  (void)result;
  const LifeRow& row = kLifeTable[static_cast<std::size_t>(options_.life_level)];
  PlayerStats& stats = stats_[static_cast<std::size_t>(lane)];
  const bool remix = options_.flight != nullptr || (options_.option_words[1] & 0x800) != 0;
  // STAGE BREAK: GameOptions keeps the 1st's meaning (stage_break + 1 = the 2nd's value).
  const bool stage_can_fail = options_.stage >= options_.stage_break + 1;
  if (!options_.demo && !battle_) {
    const bool past_grace = clock_.row > grace_rows_;
    if (!remix && stats.life < 3.0f && stage_can_fail && !stats.danger && past_grace) {
      stats.danger = true;
      danger_frames_ = 0;
    }
    if (remix && stats.life < 3.0f && !stats.danger && past_grace) {
      stats.danger = true;
      danger_frames_ = 0;
    }
  }
  if (stats.life >= 3.0f && stats.danger) {
    stats.danger = false;
    danger_frames_ = 0;
  }
  if (stats.life <= row.minimum) {
    stats.life = row.minimum;
    if (!options_.demo && !battle_ && (stage_can_fail || remix)) {
      const bool settled = stats.state == LifeState::kAbsent || stats.state == LifeState::kBelowLine ||
                           stats.state == LifeState::kCleared;
      if (!settled && danger_frames_ > 600) stats.state = LifeState::kFailed;
    }
  }
  if (stats.life > 42.0f) stats.life = 42.0f;
}

LifeState Game::lane_state(std::size_t lane) const { return stats_[lane].state; }

void Game::update_end_states() {
  // Decide how each player finished once the chart is over.
  if (rows_.empty()) return;
  const double seconds = static_cast<double>(tick_) / FixedClock::kHz;
  const int current_row = static_cast<int>((seconds - chart_.first_row_s) / chart_.row_seconds);
  if (battle_) {
    // Battle cannot be lost; five rows after the last step both have cleared.
    (void)current_row;
    if (last_step_row_index_ + kEndRowsAfterLast <= clock_.row) {
      for (PlayerStats& stats : stats_) stats.state = LifeState::kCleared;
    }
    return;
  }
  // 2nd: five rows after the last step each player is settled: below the
  // line with 1 or less of life, or with more Miss than half of their step rows.
  (void)current_row;
  if (last_step_row_index_ + kEndRowsAfterLast <= clock_.row) {
    for (std::size_t lane = 0; lane < 2; ++lane) {
      PlayerStats& stats = stats_[lane];
      if (stats.state == LifeState::kFailed || stats.state == LifeState::kAbsent) continue;
      stats.state = stats.life <= 1.0f || lane_rows_[lane] / 2 < stats.late_misses ? LifeState::kBelowLine
                                                                                   : LifeState::kCleared;
    }
  }

  const bool danger = uses_lane_[0] && uses_lane_[1] ? stats_[0].danger && stats_[1].danger
                      : uses_lane_[0]               ? stats_[0].danger
                                                    : stats_[1].danger;
  if (danger) ++danger_frames_;
}

void Game::update_ending() {
  // The result animation is drawn from gameview.bga. The counter
  // only runs the ending; the clip time is a separate value that is held or
  // jumps, so "stage clear" and "stage failed" are different parts of the clip.
  const auto is = [&](std::size_t lane, std::initializer_list<LifeState> states) {
    return std::find(states.begin(), states.end(), lane_state(lane)) != states.end();
  };

  if (is(0, {LifeState::kFailed, LifeState::kAbsent}) && is(1, {LifeState::kFailed, LifeState::kAbsent})) {
    ending_ = Ending::kFail;
    ++ending_counter_;
    if (ending_phase_ == 0) {
      if (ending_counter_ < kFailEndingHide) {
        ending_time_ = ending_counter_;
      } else {
        hide_playfield_ = true;
        ending_time_ = kFailEndingHide;
      }
      if (ending_counter_ == 0x16) {
        audio_stop_ = true;
        sounds_.play(sfx::kFailEnding, 7);
      } else if (ending_counter_ > 0xef) {
        ending_phase_ = 1;
        ending_counter_ = 0;
        ending_time_ = 0;
      }
    } else {
      ending_time_ = std::min(ending_counter_, 0xf0);
      if (ending_counter_ > 0x77) ending_brightness_ = std::max(0.0f, ending_brightness_ - 0.02f);
      if (ending_counter_ > 0xef) {
        ending_counter_ = 0xf0;
        ended_ = true;
      }
    }
    return;
  }
  if (is(0, {LifeState::kFailed, LifeState::kBelowLine, LifeState::kAbsent}) &&
      is(1, {LifeState::kFailed, LifeState::kBelowLine, LifeState::kAbsent})) {
    ending_ = Ending::kBelowLine;
    ++ending_counter_;
    ending_time_ = ending_counter_ < 0x1f ? ending_counter_ : ending_counter_ + 0x70;
    if (ending_time_ > 0xd8) blackout_ = true;
    if (ending_time_ > 0x167) ending_brightness_ = std::max(0.0f, ending_brightness_ - 0.02f);
    if (ending_counter_ == 0xf) audio_stop_ = true;
    if (ending_counter_ >= 0x1e0) {
      ending_counter_ = 0x1e0;
      ended_ = true;
    }
    return;
  }
  if (lane_state(0) == LifeState::kCleared || lane_state(1) == LifeState::kCleared) {
    ending_ = Ending::kClear;
    ++ending_counter_;
    ending_time_ = std::min(ending_counter_, battle_ ? 0x1e : 0x78);
    if (ending_counter_ >= (battle_ ? 0x3c : 0xf0)) {
      ending_counter_ = 0xf0;
      ended_ = true;
    }
  }
}

bool Game::take_audio_stop() {
  const bool stop = audio_stop_;
  audio_stop_ = false;
  return stop;
}

void Game::run_frame() {
  // The original draws receptors before judging, and advances them as it draws.
  drawn_receptors_ = receptors_;
  for (ReceptorSet& lane : receptors_) {
    for (ReceptorFx& fx : lane) {
      if (fx.state != ReceptorState::kIdle && ++fx.timer >= kReceptorFxFrames) fx = {};
    }
  }

  // Once per frame: Battle draws its bar, then moves the knot.
  if (battle_ && !hide_playfield_) update_battle_bar();

  drawn_judgment_ = judgment_;
  for (std::size_t lane = 0; lane < 2; ++lane) {
    drawn_judgment_[lane].combo = stats_[lane].combo;
    JudgmentFx& text = judgment_[lane];
    if (text.active && ++text.timer > kJudgmentFrames) text = {};
  }

  // 2nd (once per pass of the game loop): the dancer moves, then its lights fade.
  if (options_.show_dancer && options_.dancer != nullptr && !hide_playfield_) {
    options_.dancer->frame();
    lights_.tick();
  }

  // The camera advances one key every second frame.
  if (options_.flight != nullptr && !hide_playfield_) {
    if (++flight_counter() > static_cast<int>(options_.flight->camera.size()) * 2) flight_counter() = 0;
  }

  ++flicker_frame_;
  if (!options_.demo) {
    update_ending();
    update_end_states();
  }
}

void Game::step() {
  // 2nd: once per 240 Hz step: the clock, the beat flash, then the judging.
  update_clock();
  if (clock_.beat_changed) {
    beat_flash_ = kBeatFlashTicks;
  } else if (beat_flash_ > 0) {
    --beat_flash_;
  }
  update_stage_cues();
  if (options_.demo) {
    for (int lane = 0; lane < 2; ++lane) {
      if (uses_lane_[static_cast<std::size_t>(lane)]) autoplay_lane(lane);
    }
  } else {
    // Between two rows the window is closed for a step, and the masks are cleared.
    if (!clock_.open) pad_mask_ = {};
    apply_input();
    if (clock_.started) {
      for (int lane = 0; lane < 2; ++lane) {
        if (!uses_lane_[static_cast<std::size_t>(lane)]) continue;
        if (options_.auto_play) auto_perfect_lane(lane);
        else judge_lane(lane);
      }
    }
  }

  if (tick_ % kStepsPerFrame == 0) run_frame();
  ++tick_;
}

void Game::update_stage_cues() {
  // On the step the row changes, in every song: the ceiling lights take turns, and
  // the cues of the row light the walls; column 10 also cuts the dancer's camera.
  // The cabinet lamps it also drives are not reproduced.
  if (!clock_.row_changed) return;
  light_toggle_ = !light_toggle_;
  lights_.trigger(3);
  if (!light_toggle_) lights_.trigger(4);
  lights_.trigger(5);
  lights_.trigger(6);
  const int row = clock_.cue_row;
  const std::uint8_t cue =
      row >= 0 && static_cast<std::size_t>(row) < chart_.cues.size() ? chart_.cues[static_cast<std::size_t>(row)] : 0;
  if ((cue & 1) != 0) {
    if (options_.dancer != nullptr) options_.dancer->cut_camera();
    lights_.trigger(2);
  }
  if ((cue & 2) != 0) {
    lights_.trigger(0);
    lights_.trigger(1);
  }
}

bool Game::finished() const {
  if (!options_.demo) return ended_;
  // The demo ends after 51 seconds of song, or with the first coin.
  return static_cast<double>(tick_) / FixedClock::kHz >= kDemoSeconds ||
         (options_.coins != nullptr && options_.coins->has_coins());
}

void Game::draw_bga(DrawList& out, double seconds) const {
  if (options_.show_dancer && options_.dancer != nullptr) {
    // Not while the end animation hides the field.
    if (!hide_playfield_) options_.dancer->draw(out, lights_);
    return;
  }
  if (options_.flight != nullptr) {
    const int last = static_cast<int>(options_.flight->camera.size()) - 1;
    const int frame = std::clamp(flight_counter() / 2, 0, last);
    out.set_scene(options_.flight, scene_matrix(options_.flight->camera[static_cast<std::size_t>(frame)]),
                  scene_base_model(frame));
    return;
  }
  const double t = seconds * kBgaTicksPerSecond - bga_.strt * 0.6;
  layers_.draw(out, static_cast<float>(std::max(0.0, t)), 1.0f);
}

void Game::draw_arrow_tile(DrawList& out, int sheet, int frame, float x, float y, float w, float h, int turn,
                           float alpha) const {
  const Texture& texture = arrow_textures_[static_cast<std::size_t>(sheet)];
  if (!texture.valid()) return;
  const auto u0 = static_cast<float>(kCell * (frame % kGrid));
  const auto v0 = static_cast<float>(kCell * (frame / kGrid));
  emit_quad(out, texture, x, y, w, h, u0, v0, u0 + kArrowSize, v0 + kArrowSize, kIdentity,
            {1.0f, 1.0f, 1.0f, alpha}, turn);
}

float Game::column_x(int lane, int column) const {
  if (options_.double_play) return kDoubleColumnX[static_cast<std::size_t>(column)];
  return kColumnX[static_cast<std::size_t>(lane)][static_cast<std::size_t>(column)];
}

void Game::draw_receptors(DrawList& out) const {
  const int beat_frame = beat_flash_ > 0 ? 1 : 0;
  for (int lane = 0; lane < 2; ++lane) {
    const auto l = static_cast<std::size_t>(lane);
    if (!uses_lane_[l]) continue;
    const int pads = options_.double_play ? 2 : 1;

    for (int pad = 0; pad < pads; ++pad) {
      for (int ordered : kReceptorDrawOrder) {
        const int column = ordered + pad * 5;
        const auto art = static_cast<std::size_t>(ordered);
        const ReceptorFx& fx = drawn_receptors_[l][static_cast<std::size_t>(column)];
        const auto t = static_cast<std::size_t>(std::min(fx.timer, kReceptorFxFrames - 1));
        const float scale = fx.state == ReceptorState::kHit       ? kHitScale[t]
                            : fx.state == ReceptorState::kPressed ? kPressScale[t]
                                                                  : 1.0f;
        const float half = std::floor(kReceptorBaseSize / 2.0f);
        const float x = column_x(lane, column);
        const auto size = std::round(kReceptorBaseSize * scale);
        draw_arrow_tile(out, kReceptorSheet[art], kReceptorBaseFrame[art] + beat_frame,
                        std::round(x + half - half * scale), std::round(kReceptorY + half - half * scale), size,
                        size, kTurn[art]);
      }
    }

    for (int column = 0; column < columns(); ++column) {
      const auto c = static_cast<std::size_t>(column);
      const ReceptorFx& fx = drawn_receptors_[l][c];
      if (fx.state == ReceptorState::kIdle) continue;
      const auto t = static_cast<std::size_t>(std::min(fx.timer, kReceptorFxFrames - 1));
      const auto art = static_cast<std::size_t>(column % 5);
      const bool center = art == 2;
      const bool hit = fx.state == ReceptorState::kHit;
      const int sheet = hit ? (center ? kHitFxSheetCenter[t] : kHitFxSheet[t])
                            : (center ? kPressFxSheetCenter[t] : kPressFxSheet[t]);
      const int frame = hit ? (center ? kHitFxFrameCenter[t] : kHitFxFrame[t])
                            : (center ? kPressFxFrameCenter[t] : kPressFxFrame[t]);
      draw_arrow_tile(out, sheet, frame, column_x(lane, column), kReceptorY, kArrowSize, kArrowSize, kTurn[art]);
    }
  }
}

void Game::draw_arrows(DrawList& out, double seconds) const {
  // 2nd: y = row x spacing - scroll + 35. The scroll is the clock's,
  // taken between steps so the arrows move smoothly at any frame rate.
  const ChartClock& c = clock_;
  const double t = seconds * FixedClock::kHz - kLeadInTicks - offset_ticks_;
  const double units = (t - c.start) * static_cast<double>(c.bpm);
  // The animation runs on the six-per-beat counter plus 3, divided unsigned.
  const auto six = static_cast<std::uint32_t>(c.six + 3);
  const auto phase = static_cast<std::size_t>(six % 6u);
  const float size = kArrowSize;
  const std::size_t drawn_phase = phase;
  for (const Row& row : rows_) {
    for (int lane = 0; lane < 2; ++lane) {
      const auto l = static_cast<std::size_t>(lane);
      const double scroll = units * c.rows_per_beat * spacing_[l] / kBeatUnits;
      const double y = static_cast<double>(row.chart.index) * spacing_[l] - scroll + kHitY;
      if (y <= -64.0 || y >= 480.0) continue;
      if (row.judged[l] == Judgment::kPerfect || row.judged[l] == Judgment::kGreat) continue;
      // 0x8000 (code 79579579): only the first row with steps of the chart
      // is drawn; every other row is still played, unseen.
      if ((options_.option_words[l] & 0x8000) && row.chart.index != first_step_row_) continue;
      // Vanish fades the arrows out above y = 228, 1% per pixel.
      float alpha = 1.0f;
      if ((options_.option_words[l] & option_bits::kVanish) && y < kVanishStartY) {
        alpha = std::max(0.0f, 1.0f - static_cast<float>(kVanishStartY - y) * kVanishFade);
      }
      for (int column = 0; column < columns(); ++column) {
        if ((row.chart.mask[l] >> column) & 1) {
          const auto art = static_cast<std::size_t>(column % 5);
          draw_arrow_tile(out, kSheet[art][drawn_phase], kFrame[art][drawn_phase], column_x(lane, column),
                          static_cast<float>(y), size, size, kTurn[art], alpha);
        }
      }
    }
  }
}

const Game::ResolvedQuad* Game::hud_sprite(int id) const {
  const auto index = static_cast<std::size_t>(id);
  return index < hud_quads_.size() && hud_quads_[index].texture.valid() ? &hud_quads_[index] : nullptr;
}

void Game::draw_sprite(DrawList& out, int id, float scale, float offset_y, Color color) const {
  const ResolvedQuad* q = hud_sprite(id);
  if (q == nullptr) return;
  // Scaling is around the center, using integer half sizes.
  const float half_w = std::floor(q->w / 2.0f);
  const float half_h = std::floor(q->h / 2.0f);
  emit_quad(out, q->texture, std::round(q->x + half_w - half_w * scale),
            std::round(q->y + half_h - half_h * scale) + offset_y, std::round(q->w * scale),
            std::round(q->h * scale), q->u0, q->v0, q->u1, q->v1, kIdentity, color, 0);
}

void Game::draw_judgment(DrawList& out, int lane) const {
  const auto l = static_cast<std::size_t>(lane);
  const JudgmentFx& text = drawn_judgment_[l];
  if (!text.active) return;

  const int base = options_.double_play ? kTextSpriteDouble : lane == 0 ? kTextSpritePlayer1 : kTextSpritePlayer2;
  const auto t = static_cast<std::size_t>(std::min(text.timer, 19));
  int id = base;
  float scale = kTextGrowScale[t];
  switch (text.result) {
    case Judgment::kGreat: id = base - 1; break;
    case Judgment::kGood: id = base - 2; break;
    case Judgment::kPressMiss: id = base - 3; scale = kTextBounceScale[t]; break;
    case Judgment::kLateMiss: id = base - 4; scale = kTextBounceScale[t]; break;
    default: break;
  }
  draw_sprite(out, id, scale, 0.0f, {1.0f, 1.0f, 1.0f, 1.0f});

  if (text.combo < 4 || !combo_digits_.valid()) return;
  const float alpha = std::min(1.0f, static_cast<float>(t) * 0.1f);
  const Color color = {1.0f, 1.0f, 1.0f, alpha};
  const float bounce = kTextBounceScale[t];
  const int label = options_.double_play ? kComboLabelDouble : lane == 0 ? kComboLabelPlayer1 : kComboLabelPlayer2;
  draw_sprite(out, label, 1.0f, std::round(64.0f - bounce * 64.0f), color);

  float x = options_.double_play ? kComboDigitXDouble : lane == 0 ? kComboDigitX1 : kComboDigitX2;
  const std::string digits = zero_padded(text.combo, 3);
  const float y = std::round(318.0f - bounce * 64.0f);
  for (char digit : digits) {
    const int frame = digit - '0';
    const auto u0 = static_cast<float>(64 * (frame % 4));
    const auto v0 = static_cast<float>(64 * (frame / 4));
    // The whole cell, less its last row and column, goes into the tile.
    emit_quad(out, combo_digits_, x, y, 64.0f, 64.0f, u0, v0, u0 + 63.0f, v0 + 63.0f, kIdentity, color, 0);
    x += kComboDigitStep;
  }
}

void Game::draw_score(DrawList& out, int lane) const {
  const Color white = {1.0f, 1.0f, 1.0f, 1.0f};
  draw_sprite(out, lane == 0 ? kScoreLabelPlayer1 : kScoreLabelPlayer2, 1.0f, 0.0f, white);
  if (!score_digits_.valid()) return;
  float x = lane == 0 ? kScoreDigitX1 : kScoreDigitX2;
  for (char digit : zero_padded(stats_[static_cast<std::size_t>(lane)].points, 7)) {
    const int frame = digit - '0';
    const auto u0 = static_cast<float>(32 * (frame % 8));
    const auto v0 = static_cast<float>(39 * (frame / 8));
    // The whole 32x39 cell, less its last row and column, is squeezed into the 32x35 tile.
    emit_quad(out, score_digits_, x, kScoreDigitY, 32.0f, 35.0f, u0, v0, u0 + 31.0f, v0 + 38.0f, kIdentity, white, 0);
    x += kScoreDigitStep;
  }
}

void Game::draw_life_bar(DrawList& out, int lane) const {
  // 2nd: the frame (0x4a / 0x49), then the fill (0x48 / 0x47) on every other
  // frame drawn. Each player has a toggle of its own that is never reset.
  const auto l = static_cast<std::size_t>(lane);
  const Color white = {1.0f, 1.0f, 1.0f, 1.0f};
  const float life = stats_[l].life;
  // The original rounds toward zero (it sets the x87 rounding to chop).
  const auto width = std::max(6.0f, life >= 0.0f ? std::trunc(life) * 6.0f : 0.0f) + 2.0f;
  int& toggle = life_toggles()[l];
  toggle = (toggle + 1) % 2;
  draw_sprite(out, kLifeBaseSprite[l], 1.0f, 0.0f, white);
  if (toggle == 0 && !options_.steady_hud) return;
  // Anti screen burn: lit on every frame at half strength, what the eye sees of the flicker.
  const Color fill = options_.steady_hud ? Color{1.0f, 1.0f, 1.0f, 0.5f} : white;
  const ResolvedQuad* q = hud_sprite(kLifeFillSprite[l]);
  if (q == nullptr) return;
  const auto texture_w = static_cast<float>(q->texture.width);
  if (lane == 0) {
    emit_quad(out, q->texture, q->x + texture_w - width, q->y, width, q->h, q->u0 + texture_w - width, q->v0,
              q->u0 + texture_w, q->v1, kIdentity, fill, 0);
  } else {
    emit_quad(out, q->texture, q->x, q->y, width, q->h, q->u0, q->v0, q->u1 + texture_w - width, q->v1, kIdentity,
              fill, 0);
  }
}

void Game::draw_sprite_at(DrawList& out, int id, float x, float y) const {
  const ResolvedQuad* q = hud_sprite(id);
  if (q == nullptr) return;
  emit_quad(out, q->texture, x, y, q->w, q->h, q->u0, q->v0, q->u1, q->v1, kIdentity, {1.0f, 1.0f, 1.0f, 1.0f}, 0);
}

void Game::draw_icons(DrawList& out, int lane) const {
  // 2nd: player 1 at x = 4 and player 2 at x = 600; the modifiers stack down the screen.
  const auto l = static_cast<std::size_t>(lane);
  const std::uint32_t word = options_.option_words[l];
  const float x = kIconX[l];
  float y = kIconStartY;
  // The chart turned 180 degrees (0x80) goes first, higher up.
  if (word & 0x80) {
    y = 0x50;
    draw_sprite_at(out, 0x36, x, y);
  }
  const auto next = [&](int id) {
    y += kIconStepY;
    draw_sprite_at(out, id, x, y);
  };
  if (word & option_bits::kRandom) next(0x37);
  if (word & 0x8000) next(0x38);
  // REMIX (0x800): player 2's routine asks for piece 0x800, which does not exist.
  if (word & 0x0800) next(lane == 0 ? 0x40 : 0x800);
  if (word & option_bits::kSpeedMask) next(0x3c);
  if ((word & option_bits::kModeMask) == option_bits::kModeDouble) next(0x3b);
  if (word & option_bits::kMirror) next(0x3e);
  if (word & option_bits::kVanish) next(0x3d);
  if (word & option_bits::kCopy) {
    draw_sprite_at(out, 0x3f, x, y + kIconStepY);
  } else if (word & option_bits::kCopyReversed) {
    draw_sprite_at(out, 0x39, x, y + kIconStepY);
  }
}

void Game::draw_credits(DrawList& out) const {
  if (options_.coins == nullptr) return;
  const bool p1 = uses_lane_[0] && !options_.demo;
  const bool p2 = uses_lane_[1] && !options_.double_play && !options_.demo;
  credit_hud_.draw(out, *options_.coins, options_.demo ? CreditHud::Screen::kDemo : CreditHud::Screen::kPlay, p1, p2,
                   options_.double_play, flicker_frame_);
}

void Game::draw_stage(DrawList& out) const {
  // 2nd: stage n is piece 0x16 - (n - 1) and the last stage FINAL (0x11).
  // Battle counts BATTLE STAGE NUMBER, REMIX (0x800) 2 stages and DOUBLE 3; everything
  // else, STAGE NUMBER. (Battle's own place on the screen is still to come.)
  const std::uint32_t flags = options_.option_words[1];
  const int count = (flags & option_bits::kBattle) != 0 ? options_.battle_stage_count
                    : options_.flight != nullptr || (flags & 0x800) != 0 ? kRemixStages
                    : options_.double_play                               ? kDoubleStages
                                                                         : options_.stage_count;
  const int stage = options_.stage;
  if (stage > 0 && stage < count) {
    draw_sprite(out, kStageFirstSprite - (stage - 1), 1.0f, 0.0f, {1.0f, 1.0f, 1.0f, 1.0f});
  } else if (stage == count) {
    draw_sprite(out, kFinalStageSprite, 1.0f, 0.0f, {1.0f, 1.0f, 1.0f, 1.0f});
  }
}

void Game::update_battle_bar() {
  // The knot heads for 1000 - 1000 x (pull 1 / both pulls), cut toward zero, one
  // pixel per frame, and stays between 300 and 700. Player 1 pulls it to the left.
  BattleBar& bar = battle_bar();
  knot_drawn_ = bar.knot;
  const int sum = bar.pulls[0] + bar.pulls[1];
  if (sum <= 0) return;
  const double ratio = static_cast<double>(bar.pulls[0]) / static_cast<double>(sum);
  const int target = static_cast<int>(std::trunc(1000.0 - ratio * 1000.0));
  if (target < bar.knot) --bar.knot;
  else if (target > bar.knot) ++bar.knot;
  bar.knot = std::clamp(bar.knot, 300, 700);
}

void Game::draw_battle_bar(DrawList& out) const {
  // The frame of the bar, at the places of its pieces.
  const Color white = {1.0f, 1.0f, 1.0f, 1.0f};
  for (int id : {0x45, 0x46, 0x43, 0x44, 0x41, 0x42}) draw_sprite(out, id, 1.0f, 0.0f, white);
  const auto knot = static_cast<float>(knot_drawn_);
  if (white_.valid()) {
    const auto rect = [&](float x0, float x1, float y, float h, Color near_color, Color far_color) {
      // The near edge is x0, the far one x1, whichever side they are on.
      out.quad(white_.id, {x0, y, 0.5f, 0.5f, near_color}, {x1, y, 0.5f, 0.5f, far_color},
               {x1, y + h, 0.5f, 0.5f, far_color}, {x0, y + h, 0.5f, 0.5f, near_color});
    };
    // Red at 0.6, 4 high at y = 20, from the middle of the screen to the knot.
    const Color red = {1.0f, 0.0f, 0.0f, 0.6f};
    rect(320.0f, 320.0f + (knot - 500.0f), 20.0f, 4.0f, red, red);
    // On each beat two white streaks run out of the knot (24 steps long): 84
    // pixels at the start, fading from 1 to 0.3 at their far end.
    const auto streak = static_cast<float>(beat_flash_ * 84 / 24);
    const Color solid = {1.0f, 1.0f, 1.0f, 1.0f};
    const Color faded = {1.0f, 1.0f, 1.0f, 0.3f};
    rect(knot - 200.0f, knot - 200.0f - streak, 20.0f, 4.0f, solid, faded);
    rect(knot - 160.0f, knot - 160.0f + streak, 20.0f, 4.0f, solid, faded);
  }
  for (int lane = 0; lane < 2; ++lane) draw_icons(out, lane);

  // After the knot moves: the stage rides on it, centered at knot - 180.
  int piece = -1;
  const int stage = options_.stage;
  if (stage > 0 && stage < options_.battle_stage_count) piece = kStageFirstSprite - (stage - 1);
  else if (stage == options_.battle_stage_count) piece = kFinalStageSprite;
  const ResolvedQuad* q = piece >= 0 ? hud_sprite(piece) : nullptr;
  if (q == nullptr) return;
  const float x = static_cast<float>(battle_bar().knot - 0xb4) - std::trunc(q->w / 2.0f);
  emit_quad(out, q->texture, x, q->y, q->w, q->h, q->u0, q->v0, q->u1, q->v1, kIdentity, white, 0);
}

void Game::draw(DrawList& out, double alpha) const {
  const double seconds = (static_cast<double>(tick_) + alpha) / FixedClock::kHz;
  if (!blackout_) {
    // Once the fail clip hides the playfield, the song's BGA goes too.
    if (!hide_playfield_) draw_bga(out, seconds);
    const bool danger = uses_lane_[0] && uses_lane_[1] ? stats_[0].danger && stats_[1].danger
                        : uses_lane_[0]               ? stats_[0].danger
                                                      : stats_[1].danger;
    if (danger && !hide_playfield_) {
      gameview_layers_.draw(out, static_cast<float>(danger_frames_ % 300 + 0x348), 1.0f);
    }
    if (!hide_playfield_) {
      draw_receptors(out);
      draw_arrows(out, seconds);
      for (int lane = 0; lane < 2; ++lane) {
        if (uses_lane_[static_cast<std::size_t>(lane)]) draw_judgment(out, lane);
      }
      if (!options_.demo && options_.show_score) {
        for (int lane = 0; lane < 2; ++lane) {
          if (uses_lane_[static_cast<std::size_t>(lane)]) draw_score(out, lane);
        }
      }
      if (battle_) {
        // Battle has its bar (and the stage on the knot) instead of life bars.
        draw_battle_bar(out);
      } else {
        for (int lane = 0; lane < 2; ++lane) {
          if (!uses_lane_[static_cast<std::size_t>(lane)]) continue;
          draw_life_bar(out, lane);
          draw_icons(out, lane);
        }
        if (!options_.demo) draw_stage(out);
      }
    }
  }

  if (options_.debug == 1 || options_.debug == 2) {
    // The CD position (minutes, seconds, 1/75 s), the 240 Hz clock, player 2's
    // scroll and how often the clock could not follow the CD (the port never resyncs).
    const int frames75 = static_cast<int>(std::max(0.0, seconds) * 75.0);
    const ChartClock& c = clock_;
    const double units = (static_cast<double>(c.t) - c.start) * static_cast<double>(c.bpm);
    const int scroll = static_cast<int>(units * c.rows_per_beat * spacing_[1] / kBeatUnits);
    char line[64];
    std::snprintf(line, sizeof(line), "%02d:%02d:%02d %5d %5d %d", frames75 / 4500, frames75 / 75 % 60, frames75 % 75,
                  static_cast<int>(tick_), scroll, 0);
    credit_hud_.draw_text(out, 0.0f, 0.0f, line, {1.0f, 1.0f, 1.0f, 1.0f}, 2);
  }

  // The ending goes over the playfield and under the credits.
  if (ending_ == Ending::kFail) {
    const float t = static_cast<float>(ending_time_ + (ending_phase_ == 0 ? 600 : 240));
    gameview_layers_.draw(out, t, ending_phase_ == 0 ? 1.0f : ending_brightness_);
  } else if (ending_ == Ending::kBelowLine) {
    gameview_layers_.draw(out, static_cast<float>(ending_time_), ending_brightness_);
  } else if (ending_ == Ending::kClear) {
    gameview_layers_.draw(out, static_cast<float>(ending_time_), 1.0f);
  }

  if (!hide_playfield_) draw_credits(out);
  if (options_.demo) draw_demo_label(out);
  ++drawn_frames_;
}

void Game::draw_demo_label(DrawList& out) const {
  // The two DEMO PLAY sprites alternate on each frame drawn. In footage
  // of the real machine the bright frame is the one where the left life bar is lit.
  Color color = drawn_frames_ % 2 == 0 ? Color{1.0f, 1.0f, 0.3f, 1.0f} : Color{0.3f, 0.3f, 0.0f, 0.3f};
  // Anti screen burn: one color that blends like the two frames together
  // (0.5 * bright + 0.5 * (0.3 * dark + 0.7 * background)).
  if (options_.steady_hud) color = {0.8385f, 0.8385f, 0.2308f, 0.65f};
  // 2nd: pieces 0x0e and 0x0f of GAMESCR.SPR.
  draw_sprite(out, 0x0e, 1.0f, 0.0f, color);
  draw_sprite(out, 0x0f, 1.0f, 0.0f, color);
}

void Game::draw_overlay(DrawList& out, float time, float brightness) const {
  gameview_layers_.draw(out, time, brightness);
}

char Game::grade(int player) const {
  // 2nd, for player 1 and player 2:
  // p = (Perfect + 0.9 Great - 0.5 Bad - Miss + 0.03 combo) / rows judged.
  // Read literally, both players use player 2's best combo, and only with
  // GAME MODE = NORMAL.
  const auto p = static_cast<std::size_t>(player);
  const auto& t = stats_[p].tally;
  const int judged = t[0] + t[1] + t[2] + t[3] + t[4];
  // 38f44 adds on the x87 (Great x 0.9 + Perfect, then Bad and Miss) and only rounds to
  // a float where it stores: the sum, the sum with the combo, and the ratio.
  float sum = static_cast<float>(static_cast<double>(t[1]) * static_cast<double>(0.9f) + t[0] + t[3] * -0.5 + t[4] * -1.0);
  if (options_.show_score) {
    sum = static_cast<float>(static_cast<double>(stats_[1].max_combo) * static_cast<double>(0.03f) + sum);
  }
  const float ratio = judged > 0 ? static_cast<float>(static_cast<double>(sum) / judged) : 0.0f;
  if (ratio >= 0.98f && t[3] == 0 && t[4] == 0) return 'S';
  if (ratio >= 0.9f) return 'A';
  if (ratio >= 0.8f) return 'B';
  if (ratio >= 0.7f) return 'C';
  if (ratio >= 0.6f) return 'D';
  return stats_[p].state == LifeState::kCleared ? 'D' : 'F';
}

}  // namespace piu
