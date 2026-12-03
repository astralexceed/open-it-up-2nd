// Counting animation, grade reveal, closing fade and drawing of the results screen.

#include "core/results.h"

#include <algorithm>
#include <string>

namespace piu {
namespace {

// 2nd: GAMESCR.SPR has 115 pieces; DANCE GRADE uses 0x60-0x72.
constexpr int kSpriteCount = 0x73;
constexpr int kStepsPerFrame = 4;
// The timer counts at 60 Hz: the interrupt runs at 240 Hz and adds one every fourth call.
constexpr int kRowDelayFrames = 20;
// 2nd: the wait after the count is 30 frames (the 1st waited 60).
constexpr int kHoldFrames = 30;
constexpr int kFinalFrames = 180;
constexpr int kLetterSoundFrame = 61;
constexpr float kRowFadePerFrame = 0.05f;
constexpr float kCloseFadePerFrame = 0.02f;
constexpr int kCloseFirstOverlayTime = 0xf0;
constexpr int kCloseLastOverlayTime = 0x1e0;

constexpr std::array<int, 6> kRowY = {0x61, 0x91, 0xc4, 0xf4, 0x124, 0x154};
// The rows: Perfect, Great, Good, Bad, Miss; Max Combo is two pieces.
constexpr std::array<int, 5> kRowLabel = {0x66, 0x65, 0x64, 0x63, 0x62};
constexpr std::array<int, 2> kMaxComboLabels = {0x60, 0x61};
constexpr std::array<int, 2> kDigitX = {0x49, 0x1ea};
constexpr std::array<float, 2> kScoreX = {0x18, 0x1b0};
constexpr std::array<int, 2> kScoreLabel = {0x35, 0x34};
// The background, then the title and the two bars, which slide in.
constexpr int kBackgroundFirst = 0x6b;
constexpr int kBackgroundLast = 0x72;
constexpr int kSlideDistance = 0x19;

// In the order S, A, B, C, D, F: one piece each, drawn in black at 0.4.
constexpr std::array<std::array<int, 6>, 2> kLetters = {{{0x55, 0x54, 0x53, 0x52, 0x51, 0x50},
                                                         {0x5c, 0x5b, 0x5a, 0x59, 0x58, 0x57}}};
constexpr Color kLetterColor = {0.0f, 0.0f, 0.0f, 0.4f};

std::size_t letter_index(char grade) {
  switch (grade) {
    case 'S': return 0;
    case 'A': return 1;
    case 'B': return 2;
    case 'C': return 3;
    case 'D': return 4;
    default: return 5;
  }
}

std::string zero_padded(int value, std::size_t width) {
  std::string text = std::to_string(value);
  if (text.size() < width) text.insert(0, width - text.size(), '0');
  return text;
}

void emit(DrawList& out, const Texture& texture, float x, float y, float w, float h, float u0, float v0, float u1,
          float v1, Color color) {
  const auto tw = static_cast<float>(texture.width);
  const auto th = static_cast<float>(texture.height);
  inset_texels(u0, u1);
  inset_texels(v0, v1);
  out.quad(texture.id, {x, y, u0 / tw, v0 / th, color}, {x + w, y, u1 / tw, v0 / th, color},
           {x + w, y + h, u1 / tw, v1 / th, color}, {x, y + h, u0 / tw, v1 / th, color});
}

}  // namespace

ResultsScreen::ResultsScreen(const std::array<ResultPlayer, 2>& players, const Assets& assets, bool game_over,
                             bool battle, bool skip)
    : players_(players), battle_(battle), game_over_(game_over), overlay_time_(kCloseFirstOverlayTime) {
  if (skip) {
    phase_ = Phase::kDone;
    empty_ = true;
    return;
  }
  if (const Texture* texture = assets.texture("dec2")) digits_ = *texture;
  if (const Sprite* sprite = assets.sprite("gamescr.spr")) {
    const std::size_t count = std::min(sprite->quads.size(), static_cast<std::size_t>(kSpriteCount));
    for (std::size_t i = 0; i < count; ++i) {
      const SpriteQuad& quad = sprite->quads[i];
      const Texture* texture = assets.texture(quad.texture);
      quads_.push_back({texture != nullptr ? *texture : Texture{}, quad.x, quad.y, quad.w, quad.h, quad.u0, quad.v0,
                        quad.u1, quad.v1});
    }
  }
}

void ResultsScreen::press_center(int player) { set_center_held(player, true); }

void ResultsScreen::set_center_held(int player, bool held) {
  if (player == 0 || player == 1) center_held_[static_cast<std::size_t>(player)] = held;
}

void ResultsScreen::step() {
  if (ticks_++ % kStepsPerFrame == 0) run_frame();
}

void ResultsScreen::run_frame() {
  ++phase_frames_;
  // The slide is drawn, then moves 2 on; the wait after the count draws nothing.
  if (phase_ != Phase::kHold) {
    slide_shown_ = slide_;
    slide_ = std::min(slide_ + 2, kSlideDistance);
  }
  if (phase_ == Phase::kCounting) {
    // Each frame of the count: a player who is in and holds the center skips it.
    for (std::size_t p = 0; p < 2; ++p) {
      if (center_held_[p] && players_[p].active) skip_ = true;
    }
    bool previous_done = true;
    bool all_done = true;
    for (std::size_t row = 0; row < started_.size(); ++row) {
      if (!previous_done) {
        all_done = false;
        break;
      }
      if (!started_[row]) {
        started_[row] = true;
        start_time_[row] = phase_frames_;
        sounds_.play(sfx::kStart, 1);
      }
      bool reached = true;
      for (std::size_t p = 0; p < 2; ++p) {
        if (!players_[p].active) continue;
        shown_[row][p] = std::min(shown_[row][p] + 1, players_[p].counts[row]);
        reached = reached && shown_[row][p] == players_[p].counts[row];
      }
      previous_done = reached && phase_frames_ - start_time_[row] > kRowDelayFrames;
      all_done = all_done && previous_done;
    }
    if (all_done || skip_) {
      count_end_frame_ = phase_frames_;
      phase_ = Phase::kHold;
      phase_frames_ = 0;
    }
  } else if (phase_ == Phase::kHold) {
    if (phase_frames_ >= kHoldFrames) {
      phase_ = Phase::kFinal;
      phase_frames_ = 0;
      sounds_.play(sfx::kGrade, 2);
    }
  } else if (phase_ == Phase::kFinal && phase_frames_ <= kFinalFrames) {
    // The count runs on the frame after the 1 s timer sets its flag.
    if (phase_frames_ > kLetterSoundFrame && !letter_played_) {
      letter_played_ = true;
      play_letter();
    }
  } else if (phase_ == Phase::kFinal) {
    phase_ = game_over_ ? Phase::kClosing : Phase::kDone;
    phase_frames_ = 0;
  } else if (phase_ == Phase::kClosing) {
    // The screen dims while the closing clip plays over it. 44c84 draws first and then
    // moves both on, so its first frame is at full brightness and clip time 0xf0.
    if (phase_frames_ > 1) {
      screen_brightness_ = std::max(0.0f, screen_brightness_ - kCloseFadePerFrame);
      overlay_time_ = std::min(overlay_time_ + 1, kCloseLastOverlayTime);
    }
    if (phase_frames_ > kFinalFrames) {
      overlay_brightness_ = fade_;
      fade_ -= kCloseFadePerFrame;
      if (fade_ <= 0.0f) phase_ = Phase::kDone;
    }
  }
}

void ResultsScreen::play_letter() {
  // Battle takes another branch, which plays nothing.
  if (battle_) return;
  // The lower letter code of the two (1 S to 6 F) speaks, A to F. A side nobody played
  // keeps code 0 (both start cleared), so with one player nothing plays.
  std::array<int, 2> codes{};
  for (std::size_t p = 0; p < 2; ++p) {
    if (players_[p].active) codes[p] = static_cast<int>(letter_index(players_[p].grade)) + 1;
  }
  const int best = codes[0] >= codes[1] ? codes[1] : codes[0];
  if (best < 2 || best > 6) return;
  const int offset = best - 2;
  sounds_.play(sfx::kLetterA + offset, 3);
  sounds_.play(sfx::kVoiceA + offset, 6);
}

void ResultsScreen::draw_sprite(DrawList& out, int id, Color color, float dy) const {
  const auto index = static_cast<std::size_t>(id);
  if (index >= quads_.size() || !quads_[index].texture.valid()) return;
  const Quad& q = quads_[index];
  emit(out, q.texture, q.x, q.y + dy, q.w, q.h, q.u0, q.v0, q.u1, q.v1, color);
}

void ResultsScreen::draw_row(DrawList& out, int row, Color color, bool final_values) const {
  const auto r = static_cast<std::size_t>(row);
  if (row < 5) {
    draw_sprite(out, kRowLabel[r], color);
  } else {
    for (int id : kMaxComboLabels) draw_sprite(out, id, color);
  }
  if (!digits_.valid()) return;

  for (std::size_t p = 0; p < 2; ++p) {
    if (!players_[p].active) continue;
    const int value = final_values ? players_[p].counts[r] : shown_[r][p];
    auto x = static_cast<float>(kDigitX[p]);
    for (char digit : zero_padded(value, 3)) {
      const int frame = digit - 0x26;
      const auto u0 = static_cast<float>(32 * (frame % 8));
      const auto v0 = static_cast<float>(39 * (frame / 8));
      emit(out, digits_, x, static_cast<float>(kRowY[r]), 32.0f, 39.0f, u0, v0, u0 + 31.0f, v0 + 38.0f, color);
      x += 25.0f;
    }
  }
}

void ResultsScreen::draw(DrawList& out) const {
  if (empty_) return;
  // After the closing fade the screen stays dark until the platform moves on.
  const float b = phase_ == Phase::kClosing || (phase_ == Phase::kDone && game_over_) ? screen_brightness_ : 1.0f;
  const Color white = {b, b, b, 1.0f};
  for (int id = kBackgroundFirst; id <= kBackgroundLast; ++id) draw_sprite(out, id, white);
  const auto down = static_cast<float>(slide_shown_ - kSlideDistance);
  draw_sprite(out, 0x67, white, down);
  draw_sprite(out, 0x68, white, down);
  draw_sprite(out, 0x69, white, -down);
  draw_sprite(out, 0x6a, white, down);

  // The scores, but not in Battle.
  for (std::size_t p = 0; p < 2 && !battle_; ++p) {
    if (!players_[p].active) continue;
    draw_sprite(out, kScoreLabel[p], white);
    if (!digits_.valid()) continue;
    float x = kScoreX[p];
    for (char digit : zero_padded(players_[p].points, 7)) {
      const int frame = digit - '0';
      const auto u0 = static_cast<float>(32 * (frame % 8));
      const auto v0 = static_cast<float>(39 * (frame / 8));
      emit(out, digits_, x, 420.0f, 32.0f, 35.0f, u0, v0, u0 + 31.0f, v0 + 38.0f, white);
      x += 25.0f;
    }
  }

  if (phase_ == Phase::kCounting || phase_ == Phase::kHold) {
    // During the hold the original draws nothing, so the last frame of the count stays on
    // screen: rows that had not started are still missing.
    const int frame = phase_ == Phase::kCounting ? phase_frames_ : count_end_frame_;
    for (std::size_t row = 0; row < started_.size() && started_[row]; ++row) {
      const auto elapsed = static_cast<float>(frame - start_time_[row]);
      draw_row(out, static_cast<int>(row), {1.0f, 1.0f, 1.0f, std::min(1.0f, elapsed * kRowFadePerFrame)}, false);
    }
    return;
  }
  // Every row at its value, then the letters, which the closing fade
  // does not dim: the letter always sets its own colour.
  for (std::size_t row = 0; row < started_.size(); ++row) draw_row(out, static_cast<int>(row), white, true);
  if (battle_) {
    // On the last Battle stage: player 1 ahead 0x4d and 0x4e, behind 0x4f and
    // 0x4c, level 0x4b alone. Each is drawn black at 0.4, as the letters are.
    const int p1 = players_[0].points;
    const int p2 = players_[1].points;
    if (p1 > p2) {
      draw_sprite(out, 0x4d, kLetterColor);
      draw_sprite(out, 0x4e, kLetterColor);
    } else if (p1 < p2) {
      draw_sprite(out, 0x4f, kLetterColor);
      draw_sprite(out, 0x4c, kLetterColor);
    } else {
      draw_sprite(out, 0x4b, kLetterColor);
    }
    return;
  }
  for (std::size_t p = 0; p < 2; ++p) {
    if (!players_[p].active) continue;
    draw_sprite(out, kLetters[p][letter_index(players_[p].grade)], kLetterColor);
  }
}

}  // namespace piu
