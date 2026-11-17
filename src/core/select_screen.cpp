// Logic and drawing of the selection and help screens.

#include "core/select_screen.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "core/game.h"

namespace piu {
namespace {

// 2nd: the selection loop swaps buffers once per pass, one 60 Hz frame.
constexpr int kStepsPerLoop = 4;
constexpr int kStepsPer60 = 4;

constexpr int kNoSelection = 9;
constexpr int kTimeLimit = 0x4b0;
// After the title card it waits 100 frames.
constexpr int kTitleCardFrames = 100;

constexpr int kPanelDownLeft = 0;
constexpr int kPanelUpLeft = 1;
constexpr int kPanelCenter = 2;
constexpr int kPanelUpRight = 3;
constexpr int kPanelDownRight = 4;
constexpr int kPanelsPerPad = 5;

constexpr int kModeMusicTrack = 4;

// 2nd music screen. Where each CD sits, how fast the screen comes
// in and goes, the level dots (0x27 of cdsel on an arc).
constexpr std::array<std::array<float, 2>, 4> kSlotPos = {{{143, 142}, {494, 142}, {143, 372}, {494, 372}}};
constexpr float kEnterFade = 0.02380952425301075f;
constexpr float kLeaveFade = 0.03333333507180214f;
constexpr int kEnterFrames = 0x2a;
constexpr int kLeaveFrames = 0x1e;
constexpr int kPreviewDelay = 0x14;
constexpr int kLevelDot = 0x27;
constexpr double kDegrees = 0.01745333333333334;
// Battle, the secret mode and EVENT choose on a list of two CDs at a time,
// with 60 seconds (0xe10) instead of 20.
bool two_cd_screen(int mode) { return mode == kModeBattle || mode == kModeSecret || mode == kModeEvent; }
constexpr int kBrowseTimeLimit = 0xe10;
constexpr int kBrowseRepeat = 0x1d;    // a held arrow moves the list again after 29 frames
constexpr int kBrowseSlide = 0x1e;     // the list slides for 30 frames
constexpr float kBrowseStep = 0x17;    // 23 pixels a frame
constexpr float kBrowseFar = 690.0f;
constexpr float kDoubleMarkX = 0x12f;  // GAMESCR 0x3b on DOUBLE and REMIXDB pages
constexpr float kDoubleMarkY = 0xb4;
constexpr int kDoubleMark = 0x3b;

// 2nd mode screen. md_sel2 clip per mode, md_sel1 clip per mode
// with one player and two, the leaving clip, and
// where layers 0x15-0x19 of md_sel1 go for each corner.
constexpr std::array<int, 5> kModeOverlayClip = {0, 150, 300, 450, 600};
constexpr std::array<int, 5> kModeClipSingle = {60, 240, 420, 600, 600};
constexpr std::array<int, 5> kModeClipCouple = {1260, 1440, 1620, 1800, 1620};
constexpr std::array<int, 5> kModeLeaveClip = {960, 1110, 1260, 1410, 1560};
constexpr std::array<std::array<float, 2>, 4> kModeCornerOffset = {{{0, 0}, {353, 0}, {0, 229}, {353, 229}}};
constexpr int kModeLeaveFrames = 0x91;
// Timer: pieces 0x0a-0x0d of GAMESCR moved to (455, 18), digits 0-9 after them.
constexpr float kTimerX = 0x1c7;
constexpr float kTimerY = 0x12;

// The panels read for the codes, in its order, with the keypad digit each adds:
// down-left 1, down-right 3, center 5, up-left 7, up-right 9.
constexpr std::array<std::pair<int, char>, 5> kCodePanels = {
    {{kPanelDownLeft, '1'}, {kPanelDownRight, '3'}, {kPanelCenter, '5'}, {kPanelUpLeft, '7'}, {kPanelUpRight, '9'}}};

}  // namespace

SelectScreen::SelectScreen(const StageConfig& config, const Bga& mode_bga, const Bga& music_bga, const Bga& cd_bga,
                           const Assets& assets, CoinBox& coins, SelectSession& session, bool event_mode,
                           int stage_number, std::array<int, 2>* counters, bool unlock_all,
                           bool final_audition)
    : config_(config), coins_(coins), session_(session), mode_(mode_bga, assets, missing_),
      music_(music_bga, assets, missing_), cds_(cd_bga, assets, missing_), hud_(assets) {
  stage_number_ = stage_number;
  counters_ = counters;
  unlock_all_ = unlock_all;
  final_audition_ = final_audition;
  if (const Texture* texture = assets.texture("dec2")) digits_ = *texture;
  if (event_mode && session_.stage == 1) {
    // EVENT starts on the music screen; with two players, player 1 gets 0x1000.
    session_.mode = kModeEvent;
    session_.option_words = {};
    if (session_.players == 3) session_.option_words[0] = 0x1000;
    enter_music();
  } else if (session_.stage == 1) {
    enter_mode();
  } else {
    enter_music();
  }
}

void SelectScreen::enter_mode() {
  // 2nd: md_sel1 and md_sel2, CD track 4, no corner yet (9), 20 seconds.
  phase_ = Phase::kMode;
  session_.option_words = {};
  slots_ = {kModeEasy, kModeHard, session_.players == 3 ? kModeBattle : kModeDouble, kModeNonstop};
  previous_ = 8;
  selected_ = kNoSelection;
  confirming_ = false;
  mode_state_ = 0;
  mode_frame_ = 0;
  t_ = 0;
  confirm_t_ = 0;
  timer_start_ = frames_60_;
  track_ = kModeMusicTrack;
  events_.push_back(Event::kPlayModeMusic);
}

void SelectScreen::enter_music() {
  // cdsel.bga under md_sel2, the CD stops, no CD chosen yet (9), 20 seconds.
  phase_ = Phase::kMusic;
  load_music();
  music_state_ = 3;
}

void SelectScreen::load_music() {
  // Loading the music screen leaves the screen's state as it was.
  build_song_list();
  time_limit_ = two_cd_screen(session_.mode) ? kBrowseTimeLimit : kTimeLimit;
  previous_ = 8;
  selected_ = kNoSelection;
  preview_on_ = false;
  t_ = 0;
  mode_frame_ = 0;
  timer_start_ = frames_60_;
  events_.push_back(Event::kStopMusic);
}

void SelectScreen::build_song_list() {
  // Four songs of one stage of stage.cfg (SINGLE, DOUBLE, REMIX, REMIXDB, HIDDEN).
  songs_.assign(4, StageSong{});
  present_ = {};
  const auto copy_stage = [&](std::size_t mode, int stage) {
    if (mode >= config_.modes.size()) return;
    const auto& stages = config_.modes[mode].stages;
    if (stage < 0 || static_cast<std::size_t>(stage) >= stages.size()) return;
    const auto& list = stages[static_cast<std::size_t>(stage)];
    for (std::size_t i = 0; i < 4 && i < list.size(); ++i) {
      songs_[i] = list[i];
      present_[i] = true;
    }
  };
  const auto put = [&](std::size_t slot, std::size_t mode, std::size_t stage) {
    songs_[slot] = StageSong{};
    present_[slot] = false;
    if (mode < config_.modes.size() && stage < config_.modes[mode].stages.size() &&
        !config_.modes[mode].stages[stage].empty()) {
      songs_[slot] = config_.modes[mode].stages[stage][0];
      present_[slot] = true;
    }
  };
  const auto remove = [&](std::size_t slot) {
    songs_[slot] = StageSong{};
    present_[slot] = false;
  };
  const auto counter = [&](std::size_t i) {
    if (unlock_all_) return 200;
    return counters_ != nullptr ? (*counters_)[i] : 0;
  };
  const auto raise = [&](std::size_t i) {
    // Up to 200.
    if (counters_ != nullptr && !unlock_all_) (*counters_)[i] = std::min((*counters_)[i] + 1, 200);
  };
  constexpr std::size_t kSingle = 0, kDouble = 1, kRemix = 2, kHidden = 4;
  const int s = session_.stage - 1;
  const int previous = session_.previous_song;
  const int letter = session_.previous_letter;
  browse_index_ = 0;
  browse_list_ = 0;
  browse_dir_ = 0;
  switch (session_.mode) {
    case kModeEasy:
      copy_stage(kSingle, s);
      // Stage 2: the 3rd song cleared with S or A swaps the 4th for HIDDEN's song.
      if (s == 1 && (final_audition_ || (previous == 2 && letter <= 2))) put(3, kHidden, 0);
      break;
    case kModeHard: {
      int block = s + 3;
      if (stage_number_ == 5) block = s + 2;
      else if (stage_number_ == 3 && s == 2 && s <= previous) block = s + 4;
      copy_stage(kSingle, block);
      if (block == 4 && counter(0) < 30) remove(3);
      else if (block == 6 && counter(1) < 20) remove(3);
      if (block == 4 && previous == 0 && letter <= 3) raise(0);
      if (block == 5 && previous == 3 && letter <= 3) raise(1);
      break;
    }
    case kModeDouble:
      copy_stage(kDouble, s);
      if (s == 3) {
        if (counter(0) < 30) remove(0);
        if (counter(1) < 20) remove(3);
      }
      break;
    case kModeNonstop:
    case kModeRemixDouble:
      copy_stage(kRemix, s);
      if (s == 1) {
        if (previous == 3) put(0, kRemix, 0);
        if (letter != 1 && !unlock_all_) remove(3);
      }
      break;
    case kModeBattle:
    case kModeSecret:
    case kModeEvent:
      // The first two songs of SINGLE's first stage. It also marks the 4th slot
      // as present, though it stays empty.
      if (!config_.modes.empty() && !config_.modes[kSingle].stages.empty()) {
        const auto& list = config_.modes[kSingle].stages[0];
        for (std::size_t i = 0; i < 2 && i < list.size(); ++i) {
          songs_[i] = list[i];
          present_[i] = true;
        }
      }
      present_[3] = true;
      break;
    default: break;
  }
}

void SelectScreen::browse(int direction) {
  // Two songs a step through SINGLE (0-27), DOUBLE (28-43), REMIX (44-51) and
  // REMIXDB (52 on); OFFSET says where the list wraps (28 songs, 60 in EVENT).
  const int count = session_.mode == kModeEvent ? config_.event_browse_count : config_.browse_count;
  if (direction == 2) {
    browse_index_ -= 2;
    if (browse_index_ < 0) browse_index_ = count - 2;
    browse_dir_ = 1;
  } else {
    browse_index_ += 2;
    if (browse_index_ >= count) browse_index_ = 0;
    browse_dir_ = 2;
  }
  const int i = browse_index_;
  int row = 0;
  if (i < 0x1c) {
    browse_list_ = 0;
    row = i / 4;
  } else if (i < 0x2c) {
    browse_list_ = 1;
    row = (i - 0x1c) / 4;
  } else if (i < 0x34) {
    browse_list_ = 2;
    row = (i - 0x2c) / 4;
  } else {
    browse_list_ = 3;
    row = (i - 0x34) / 4;
  }
  // The page that leaves slides out from slots 2 and 3.
  songs_[2] = songs_[0];
  songs_[3] = songs_[1];
  present_[2] = present_[0];
  present_[3] = present_[1];
  const int column = i % 4;
  for (std::size_t slot = 0; slot < 2; ++slot) {
    songs_[slot] = StageSong{};
    present_[slot] = false;
    const auto list = static_cast<std::size_t>(browse_list_);
    if (list >= config_.modes.size() || row < 0) continue;
    const auto& stages = config_.modes[list].stages;
    if (static_cast<std::size_t>(row) >= stages.size()) continue;
    const auto& songs = stages[static_cast<std::size_t>(row)];
    const int at = column + static_cast<int>(slot);
    if (at < 0 || static_cast<std::size_t>(at) >= songs.size()) continue;
    songs_[slot] = songs[static_cast<std::size_t>(at)];
    present_[slot] = true;
  }
  // Outside EVENT the locked songs of SINGLE stay hidden, both behind CLEAR CONDITION
  // counter 0 (the original reads counter 0 for the 7th stage too).
  const int counter = unlock_all_ ? 200 : counters_ != nullptr ? (*counters_)[0] : 0;
  if (session_.mode != kModeEvent && browse_list_ == 0 && column == 2 &&
      ((row == 4 && counter < 30) || (row == 6 && counter < 20))) {
    songs_[1] = StageSong{};
    present_[1] = false;
  }
  selected_ = kNoSelection;
  previous_ = 8;
}

void SelectScreen::press(int panel) {
  if (panel >= 0 && panel < 10) {
    pressed_[static_cast<std::size_t>(panel)] = true;
    held_[static_cast<std::size_t>(panel)] = true;
  }
}

void SelectScreen::release(int panel) {
  if (panel >= 0 && panel < 10) held_[static_cast<std::size_t>(panel)] = false;
}

std::optional<SelectScreen::Event> SelectScreen::take_event() {
  if (events_.empty()) return std::nullopt;
  const Event event = events_.front();
  events_.erase(events_.begin());
  return event;
}

const StageTrack& SelectScreen::song_track() const {
  const auto cd = static_cast<std::size_t>(song().cd_id);
  return config_.tracks[std::min(cd, config_.tracks.size() - 1)];
}

// The first song leaves the font in mode 2; only the title screen puts
// mode 1 back.
int SelectScreen::font_mode() const { return session_.stage <= 1 ? 1 : 2; }

int SelectScreen::seconds_left() const { return (timer_start_ + time_limit_ - frames_60_) / 60; }

void SelectScreen::step() {
  if (ticks_ % kStepsPer60 == 0) ++frames_60_;
  if (phase_ == Phase::kTitle && ticks_ % kStepsPer60 == 0 && ++title_frames_ >= kTitleCardFrames) {
    phase_ = Phase::kDone;
    events_.push_back(Event::kDone);
  }
  if (ticks_++ % kStepsPerLoop == 0) run_loop();
}

void SelectScreen::run_loop() {
  if (phase_ == Phase::kMode) {
    // Per frame: the mode logic, late joins, codes,
    // then the drawing routine, which also moves the screen along.
    if (mode_state_ == 1) update_mode();
    update_join();
    update_codes();
    // 95197537 moved on to the music screen: the rest of this frame is that screen's.
    if (phase_ == Phase::kMusic) {
      finish_music_frame();
      return;
    }
    pressed_ = {};
    ++t_;
    ++mode_frame_;
    if (mode_state_ == 0) {
      mode_state_ = 1;
    } else if (mode_state_ == 2 && ++t_ >= kModeLeaveFrames) {
      // The music screen follows here.
      enter_music();
    }
    return;
  }
  if (phase_ != Phase::kMusic) return;
  // The music logic only while choosing, joins, codes, then the drawing,
  // which counts the frames and moves the screen along as it draws.
  if (music_state_ == 4) update_music();
  else if (music_state_ == 7) update_browse();
  update_join();
  update_codes();
  finish_music_frame();
}

void SelectScreen::finish_music_frame() {
  pressed_ = {};
  ++t_;
  ++mode_frame_;
  shown_state_ = music_state_;
  if (music_state_ == 3) {
    mode_frame_ += 3;
    shown_frame_ = mode_frame_;
    if (mode_frame_ >= kEnterFrames) {
      mode_frame_ = 0;
      music_state_ = two_cd_screen(session_.mode) ? 7 : 4;
    }
    return;
  }
  shown_frame_ = mode_frame_;
  // Once the list has slid for 30 frames with no CD picked, it settles.
  if (music_state_ == 7 && !(selected_ >= 0 && selected_ < 2) && t_ >= kBrowseSlide) browse_dir_ = 0;
  shown_dir_ = browse_dir_;
  if (music_state_ == 5 && t_ > kLeaveFrames) {
    // The CD stops and the title card follows.
    phase_ = Phase::kWaitTitle;
    selected_song_ = selected_;
    session_.browse_list = browse_list_;
    session_.previous_song = selected_;
    events_.push_back(Event::kStopMusic);
    events_.push_back(Event::kNeedTitle);
  }
}

void SelectScreen::update_join() {
  // The second player can still pay in here.
  if (session_.players == 3) return;
  // Double and REMIXDB keep the second player out; while a mode is being
  // picked, the highlighted corner counts.
  const int current_mode = phase_ == Phase::kMode ? selected_ : session_.mode;
  if (current_mode != kModeDouble && current_mode != kModeRemixDouble && coins_.can_afford_one()) {
    join_pressing_players();
  }
  // A second player turns the Double corner into Battle, label included.
  slots_[2] = session_.players == 3 ? kModeBattle : kModeDouble;
}

void SelectScreen::join_pressing_players() {
  // The press joins (sound 8, channel 1), then the credit is charged (its
  // answer unused). In EVENT the newcomer gets the copy option (0x1000).
  const bool event = coins_.event_mode();
  if (!(session_.players & 1) && pressed(kPanelCenter)) {
    sounds_.play(sfx::kStart, 1);
    session_.players |= 1;
    coins_.consume();
    if (event) session_.option_words[0] |= 0x1000;
  }
  if (!(session_.players & 2) && pressed(kPanelCenter + kPanelsPerPad)) {
    sounds_.play(sfx::kStart, 1);
    session_.players |= 2;
    coins_.consume();
    if (event) session_.option_words[1] |= 0x1000;
  }
}

void SelectScreen::apply_code(std::size_t player, const std::string& code) {
  // 2nd: the codes set options, they no longer toggle them as in
  // the 1st. Any of the 13 clears the player's 8 digits and plays sound 2 on channel 1,
  // even when its condition does not hold. None of them is a debug aid: the four new
  // ones have their own icons (0x36, 0x38) or modes (6, REMIXDB) in the game.
  std::uint32_t& word = session_.option_words[player];
  if (code == "55555555") {
    // Clear all; REMIXDB goes back to REMIX (no new list is loaded).
    word = 0;
    if (session_.mode == kModeRemixDouble) session_.mode = kModeNonstop;
  } else if (code == "55975315") {
    word |= 0x100;  // Vanish
  } else if (code == "55159357") {
    word |= 0x200;  // Mirror
  } else if (code == "55153555") {
    word = (word & ~0x70u) | 0x40;  // Speed 0x40 (8 times the spacing)
  } else if (code == "55355755") {
    word = (word & ~0x70u) | 0x20;  // Speed 0x20 (4 times)
  } else if (code == "55755595") {
    word = (word & ~0x70u) | 0x10;  // Speed 0x10 (2 times)
  } else if (code == "55797955") {
    word = (word & ~0x3000u) | 0x1000;  // Copy
  } else if (code == "55979755") {
    word = (word & ~0x3000u) | 0x2000;  // Reverse copy
  } else if (code == "51535957") {
    word |= 0x4000;  // Random
  } else if (code == "95197537") {
    // On the mode screen, while choosing: the secret mode (6), its two-CD list of SINGLE.
    if (phase_ == Phase::kMode && mode_state_ == 1) {
      session_.mode = kModeSecret;
      enter_music();
    }
  } else if (code == "17159395") {
    // On the REMIX music screen, while choosing, unless two players are in: REMIXDB.
    if (phase_ == Phase::kMusic && music_state_ == 4 && session_.mode == kModeNonstop && session_.players != 3) {
      session_.mode = kModeRemixDouble;
      load_music();
    }
  } else if (code == "79579579") {
    word |= 0x8000;  // Only the first row with steps is drawn.
  } else if (code == "13573159") {
    // Double and REMIXDB only: the chart also plays turned 180 degrees.
    if (session_.mode == kModeDouble || session_.mode == kModeRemixDouble) word |= 0x80;
  } else {
    return;
  }
  codes_[player].clear();
  sounds_.play(sfx::kCode, 1);
}

void SelectScreen::update_codes() {
  for (std::size_t player = 0; player < 2; ++player) {
    if (!(session_.players & (1 << player))) continue;
    const int base = static_cast<int>(player) * kPanelsPerPad;
    std::string& code = codes_[player];
    for (const auto& [panel, digit] : kCodePanels) {
      if (pressed(base + panel)) {
        code.push_back(digit);
        if (code.size() > 8) code.erase(0, code.size() - 8);
      }
    }
    if (code.size() == 8) apply_code(player, code);
  }
}

void SelectScreen::tick_seconds() {
  if (last_seconds_ == ticked_seconds_) return;
  ticked_seconds_ = last_seconds_;
  sounds_.play(sfx::kTick, 5);
}

void SelectScreen::update_mode() {
  // 2nd: a corner picks a mode and restarts the animation; the same corner
  // again, or the end of the 20 seconds, confirms.
  const auto pad = [&](int base) {
    const bool any = pressed(base + kPanelUpLeft) || pressed(base + kPanelUpRight) || pressed(base + kPanelDownLeft) ||
                     pressed(base + kPanelDownRight);
    if (any) {
      previous_ = selected_;
      t_ = 0;
      sounds_.play(sfx::kMove, 2);
    }
    if (pressed(base + kPanelUpLeft)) selected_ = kModeEasy;
    if (pressed(base + kPanelUpRight)) selected_ = kModeHard;
    if (pressed(base + kPanelDownLeft)) selected_ = session_.players == 3 ? kModeBattle : kModeDouble;
    if (pressed(base + kPanelDownRight)) selected_ = kModeNonstop;
  };
  if (session_.players & 1) pad(0);
  if (session_.players & 2) pad(kPanelsPerPad);
  last_seconds_ = seconds_left();
  tick_seconds();
  if (selected_ == previous_ || last_seconds_ < 1) {
    // With no corner chosen it is the default, SINGLE.
    if (selected_ == kNoSelection) selected_ = kModeEasy;
    session_.mode = selected_;
    mode_state_ = 2;
    confirming_ = true;
    t_ = 0;
    sounds_.play(sfx::kConfirm, 3);
  }
}

void SelectScreen::update_music() {
  // A corner with a song picks it (Double reads both pads); the same CD again,
  // or the end of the 20 seconds, confirms. The preview starts 20 frames after a pick.
  constexpr std::array<int, 4> kCorner = {kPanelUpLeft, kPanelUpRight, kPanelDownLeft, kPanelDownRight};
  const auto pad = [&](int base) {
    for (std::size_t slot = 0; slot < 4; ++slot) {
      if (!pressed(base + kCorner[slot]) || !present_[slot]) continue;
      previous_ = selected_;
      selected_ = static_cast<int>(slot);
      preview_on_ = false;
      t_ = 0;
      sounds_.play(sfx::kMove, 2);
      events_.push_back(Event::kStopMusic);
      // A choice of the port, not of the machine: the grade's applause does not run
      // under the preview.
      sounds_.stop(3);
      sounds_.stop(6);
    }
  };
  if ((session_.players & 1) || session_.mode == kModeDouble) pad(0);
  if ((session_.players & 2) || session_.mode == kModeDouble) pad(kPanelsPerPad);
  last_seconds_ = seconds_left();
  tick_seconds();
  if (!preview_on_ && t_ == kPreviewDelay && selected_ >= 0 && selected_ < 4 &&
      !(session_.mode == kModeEvent && selected_ == 3)) {
    track_ = songs_[static_cast<std::size_t>(selected_)].cd_id + config_.cd_preview_offset;
    events_.push_back(Event::kPreview);
    preview_on_ = true;
  }
  if (selected_ != previous_ && last_seconds_ >= 1) return;
  // The default slot is 0, so time out picks the first CD.
  if (selected_ == kNoSelection) selected_ = 0;
  if (session_.mode == kModeEvent && selected_ >= 2) session_.mode = kModeNonstop;
  t_ = 0;
  music_state_ = 5;
  sounds_.play(sfx::kConfirm, 3);
}

void SelectScreen::update_browse() {
  // Up-left and up-right pick the two CDs, down-left and down-right move the list
  // back and on; a held down arrow moves it again every 29 frames.
  const auto pad = [&](int base) {
    const bool pick0 = pressed(base + kPanelUpLeft) && present_[0];
    const bool pick1 = pressed(base + kPanelUpRight) && present_[1];
    const bool back = pressed(base + kPanelDownLeft);
    const bool on = pressed(base + kPanelDownRight);
    if (pick0 || pick1 || back || on) {
      preview_on_ = false;
      t_ = 0;
      sounds_.play(sfx::kMove, 2);
      events_.push_back(Event::kStopMusic);
      sounds_.stop(3);
      sounds_.stop(6);
    }
    if (pick0) {
      previous_ = selected_;
      selected_ = 0;
    }
    if (pick1) {
      previous_ = selected_;
      selected_ = 1;
    }
    if (back) previous_ = 2;
    if (on) previous_ = 3;
    if (t_ >= kBrowseRepeat) {
      if (held(base + kPanelDownLeft)) {
        previous_ = 2;
        t_ = 0;
        sounds_.play(sfx::kBrowse, 4);
      }
      if (held(base + kPanelDownRight)) {
        previous_ = 3;
        t_ = 0;
        sounds_.play(sfx::kBrowse, 4);
      }
    }
  };
  if (session_.players & 1) pad(0);
  if (session_.players & 2) pad(kPanelsPerPad);
  last_seconds_ = seconds_left();
  tick_seconds();
  if (!preview_on_ && t_ == kPreviewDelay && selected_ >= 0 && selected_ < 2) {
    track_ = songs_[static_cast<std::size_t>(selected_)].cd_id + config_.cd_preview_offset;
    events_.push_back(Event::kPreview);
    preview_on_ = true;
  }
  if (previous_ == 2 || previous_ == 3) browse(previous_);
  if (selected_ != previous_ && last_seconds_ >= 1) return;
  if (selected_ == kNoSelection) selected_ = 0;
  if (session_.mode == kModeEvent && selected_ >= 2) session_.mode = kModeNonstop;
  t_ = 0;
  music_state_ = 5;
  sounds_.play(sfx::kConfirm, 3);
}

std::vector<std::string> SelectScreen::title_textures() const {
  const std::string& title = song_track().title;
  std::vector<std::string> names;
  for (int i = 1; i <= 5; ++i) names.push_back(title + "_" + std::to_string(i));
  return names;
}

void SelectScreen::title_ready(const Assets& assets) {
  // A 640 x 480 picture in five files; _5 holds the right
  // column, its top 256 rows in its left half and the other 224 in its right half.
  struct Piece {
    int file;
    float x, y, w, h, u0;
  };
  constexpr std::array<Piece, 6> kPieces = {{{1, 0, 0, 256, 256, 0},
                                             {2, 256, 0, 256, 256, 0},
                                             {3, 0, 256, 256, 224, 0},
                                             {4, 256, 256, 256, 224, 0},
                                             {5, 512, 0, 128, 256, 0},
                                             {5, 512, 256, 128, 224, 128}}};
  title_.clear();
  const std::vector<std::string> names = title_textures();
  for (const Piece& piece : kPieces) {
    const Texture* texture = assets.texture("title", names[static_cast<std::size_t>(piece.file - 1)]);
    if (texture == nullptr || !texture->valid()) continue;
    title_.push_back({*texture, piece.x, piece.y, piece.w, piece.h, piece.u0, 0, piece.u0 + piece.w, piece.h});
  }
  title_frames_ = 0;
  phase_ = Phase::kTitle;
}

std::string SelectScreen::chart_name() const {
  // Double and REMIXDB play _db; two players play _2 unless one carries a copy
  // option (0x1000, 0x2000) or it is Battle; everybody else plays _1.
  const int mode = session_.mode;
  const std::uint32_t copies = (session_.option_words[0] | session_.option_words[1]) & 0x3000;
  const char* suffix = "_1";
  if (mode == kModeSecret || mode == kModeEvent) {
    // On the two-CD list the page decides: DOUBLE and REMIXDB play _db.
    if (browse_list_ == 1 || browse_list_ == 3) suffix = "_db";
    else if (session_.players == 3 && copies == 0) suffix = "_2";
    return song().name + suffix;
  }
  if (mode == kModeDouble || mode == kModeRemixDouble) suffix = "_db";
  else if (session_.players == 3 && mode != kModeBattle && copies == 0) suffix = "_2";
  return song().name + suffix;
}

void SelectScreen::draw_time(DrawList& out) const {
  // 2nd: the frame pieces 0x0a-0x0d moved to (455, 18), then "%02d" with the
  // digit pieces 0-9, 32 apart, from (455 + 0x70, 18 - 7).
  for (int id = 0x0a; id < 0x0e; ++id) hud_.draw_sprite_moved(out, id, kTimerX, kTimerY);
  const int seconds = last_seconds_ % 99;
  const int digits[2] = {std::abs(seconds / 10) % 10, std::abs(seconds % 10)};
  float x = kTimerX + 0x70;
  for (int digit : digits) {
    hud_.draw_sprite_moved(out, digit, x, kTimerY - 7);
    x += 0x20;
  }
}

void SelectScreen::draw_icons(DrawList& out) const {
  // 2nd: a fixed place per option; player 1 at x = 8, player 2 at x = 0x255.
  for (std::size_t player = 0; player < 2; ++player) {
    const std::uint32_t word = session_.option_words[player];
    const float x = player == 0 ? 8.0f : 0x255;
    const auto icon = [&](int id, float y) { hud_.draw_sprite_at(out, id, x, y); };
    if (word & 0x70) icon(0x3c, 0xbe);
    if (word & 0x100) icon(0x3d, 0xe1);
    if (word & 0x200) icon(0x3e, 0x104);
    if (word & 0x1000) icon(0x3f, 0x127);
    if (word & 0x2000) icon(0x39, 0x14a);
    if (word & 0x4000) icon(0x37, 0x16d);
    if (word & 0x80) icon(0x36, 0x190);
    if (word & 0x8000) icon(0x38, 0x1b3);
  }
}

void SelectScreen::draw_mode(DrawList& out) const {
  // 2nd: mode_ is md_sel1, music_ the md_sel2 of the language.
  const auto clip = [](int t, int length, int base) { return static_cast<float>(t % length + base); };
  if (mode_state_ == 0) return;
  if (mode_state_ == 2) {
    const auto mode = static_cast<std::size_t>(std::clamp(selected_, 0, 4));
    if (t_ < 0x3c) {
      music_.draw(out, static_cast<float>(kModeLeaveClip[mode]), 1.0f);
      music_.draw(out, static_cast<float>(t_ + 0x744), 1.0f);
      mode_.draw(out, static_cast<float>(t_ + 0x348), 1.0f);
    } else {
      music_.draw(out, static_cast<float>(kModeLeaveClip[mode] + t_ - 0x3c), 1.0f);
    }
    return;
  }
  const bool couple = session_.players == 3;
  if (selected_ >= 0 && selected_ <= 4) {
    const auto mode = static_cast<std::size_t>(selected_);
    music_.draw(out, clip(t_, 0x5a, kModeOverlayClip[mode]), 1.0f);
    mode_.draw(out, clip(t_, 0x78, couple ? kModeClipCouple[mode] : kModeClipSingle[mode]), 1.0f);
    // Battle shares the Double corner.
    const auto corner = static_cast<std::size_t>(selected_ == kModeBattle ? kModeDouble : selected_);
    for (int layer = 0x15; layer <= 0x19; ++layer) {
      mode_.draw_layer(out, layer, clip(t_, 0x78, 0x3c), 1.0f, kModeCornerOffset[corner][0], kModeCornerOffset[corner][1]);
    }
    music_.draw(out, clip(mode_frame_, 0x23, 0x6db), 1.0f);
  } else {
    music_.draw(out, clip(t_, 0x5a, 0x2ee), 1.0f);
    mode_.draw(out, couple ? 1200.0f : 0.0f, 1.0f);
    music_.draw(out, clip(mode_frame_, 0x2d, 0x690), 1.0f);
  }
  draw_time(out);
  const int p = session_.players;
  hud_.draw(out, coins_, CreditHud::Screen::kSelect, (p & 1) != 0, (p & 2) != 0, selected_ == kModeDouble, frames_60_, font_mode());
  draw_icons(out);
}

void SelectScreen::draw_levels(DrawList& out, std::size_t slots) const {
  // One dot per level on an arc beside each CD, toward the middle of the screen.
  for (std::size_t slot = 0; slot < slots; ++slot) {
    const int level = songs_[slot].level;
    const int last = level - 1;
    if (last >= 8) continue;
    const float x0 = kSlotPos[slot][0];
    const float y0 = kSlotPos[slot][1];
    for (int i = 0; i < level; ++i) {
      const double angle = static_cast<double>(-2 * last + 4 * i) * kDegrees;
      const auto y = static_cast<float>(std::sin(angle) * 240.0 + y0);
      const auto dx = static_cast<float>(std::cos(angle) * 120.0);
      const float x = slot % 2 == 0 ? x0 + dx : x0 - dx;
      cds_.draw_layer(out, kLevelDot, static_cast<float>(t_ % 30), 1.0f, x, y);
    }
  }
}

void SelectScreen::draw_music(DrawList& out) const {
  // music_ is md_sel2, cds_ is cdsel.bga, whose layer N is the CD of CD_ID N.
  int clip_mode = session_.mode;
  if (clip_mode == kModeSecret || clip_mode == kModeEvent) clip_mode = 1;
  else if (clip_mode == kModeRemixDouble) clip_mode = 3;
  const auto m = static_cast<std::size_t>(std::clamp(clip_mode, 0, 4));
  const int f = shown_frame_;
  const auto cd = [&](std::size_t slot) { return songs_[slot].cd_id; };
  if (shown_state_ == 3) {
    // Coming in: the CDs slide in from both sides as the screen brightens.
    const float b = static_cast<float>(f) * kEnterFade;
    music_.draw(out, static_cast<float>(kModeLeaveClip[m] + 0x55 - 2 * f), b);
    for (std::size_t slot = 0; slot < 4; ++slot) {
      const auto dx = static_cast<float>(slot % 2 == 0 ? (f - 0x2a) * 10 : (0x2a - f) * 10);
      cds_.draw_layer(out, cd(slot), 0.0f, b, kSlotPos[slot][0] + dx, kSlotPos[slot][1]);
    }
    music_.draw(out, static_cast<float>(f + 0x78a), b);
    return;
  }
  if (shown_state_ == 5) {
    // Leaving: the chosen CD plays its clip on its way to the middle; the rest fade out.
    const float fade = static_cast<float>(kLeaveFrames - t_) * kLeaveFade;
    music_.draw(out, static_cast<float>((f / 2) % 0x5a + kModeOverlayClip[m]), fade);
    for (std::size_t slot = 0; slot < 4; ++slot) {
      const float x0 = kSlotPos[slot][0];
      const float y0 = kSlotPos[slot][1];
      if (static_cast<int>(slot) == selected_) {
        const auto rest = static_cast<float>(0x1d - t_);
        const float x = (x0 * rest + static_cast<float>(t_ * 320)) * kLeaveFade;
        const float y = (y0 * rest + static_cast<float>(t_ * 240)) * kLeaveFade;
        cds_.draw_layer(out, cd(slot), static_cast<float>(t_ + 0x3c), 1.0f, x, y);
      } else {
        const auto dx = static_cast<float>(t_ * 20);
        cds_.draw_layer(out, cd(slot), 0.0f, fade, slot % 2 == 0 ? x0 - dx : x0 + dx, y0);
      }
    }
    return;
  }
  if (shown_state_ == 7) {
    draw_browse(out);
    return;
  }
  // Choosing.
  music_.draw(out, static_cast<float>((f / 2) % 0x5a + kModeOverlayClip[m]), 1.0f);
  for (std::size_t slot = 0; slot < 4; ++slot) cds_.draw_layer(out, cd(slot), 0.0f, 1.0f, kSlotPos[slot][0], kSlotPos[slot][1]);
  if (selected_ >= 0 && selected_ < 4) {
    const auto corner = static_cast<std::size_t>(selected_);
    for (int layer = 0x29; layer <= 0x2d; ++layer) {
      music_.draw_layer(out, layer, static_cast<float>(t_ % 0x78 + 0x960), 1.0f, kModeCornerOffset[corner][0],
                        kModeCornerOffset[corner][1]);
    }
    music_.draw(out, static_cast<float>(f % 0x23 + 0x877), 1.0f);
  } else {
    music_.draw(out, static_cast<float>(f % 0x2d + 0x834), 1.0f);
  }
  draw_levels(out, 4);
  draw_time(out);
  draw_icons(out);
  const int p = session_.players;
  hud_.draw(out, coins_, CreditHud::Screen::kSelect, (p & 1) != 0, (p & 2) != 0, session_.mode == kModeDouble, frames_60_, font_mode());
}

void SelectScreen::draw_browse(DrawList& out) const {
  // The two-CD list. The page that leaves is in slots 2 and 3.
  int clip_mode = session_.mode;
  if (clip_mode == kModeSecret || clip_mode == kModeEvent) clip_mode = 1;
  const auto m = static_cast<std::size_t>(std::clamp(clip_mode, 0, 4));
  const int f = shown_frame_;
  const auto cd = [&](std::size_t slot) { return songs_[slot].cd_id; };
  music_.draw(out, static_cast<float>((f / 2) % 0x5a + kModeOverlayClip[m]), 1.0f);
  if (browse_list_ == 1 || browse_list_ == 3) hud_.draw_sprite_at(out, kDoubleMark, kDoubleMarkX, kDoubleMarkY);
  if (selected_ >= 0 && selected_ < 2) {
    for (std::size_t slot = 0; slot < 2; ++slot) cds_.draw_layer(out, cd(slot), 0.0f, 1.0f, kSlotPos[slot][0], kSlotPos[slot][1]);
    const auto corner = static_cast<std::size_t>(selected_);
    for (int layer = 0x29; layer <= 0x2d; ++layer) {
      music_.draw_layer(out, layer, static_cast<float>(t_ % 0x78 + 0x960), 1.0f, kModeCornerOffset[corner][0],
                        kModeCornerOffset[corner][1]);
    }
    music_.draw(out, static_cast<float>(0xa50), 1.0f);
    music_.draw(out, static_cast<float>(f % 0x23 + 0x877), 1.0f);
    draw_levels(out, 2);
  } else {
    if (t_ < kBrowseSlide) {
      // Back: the new page comes in from the left and the old one leaves to the right;
      // on: the other way round.
      const auto moved = static_cast<float>(t_) * kBrowseStep;
      if (shown_dir_ == 1 || shown_dir_ == 2) {
        const bool back = shown_dir_ == 1;
        music_.draw(out, static_cast<float>(t_ + (back ? 0xa50 : 0xa6e)), 1.0f);
        for (std::size_t slot = 0; slot < 2; ++slot) {
          const float x = kSlotPos[slot][0];
          const float y = kSlotPos[slot][1];
          cds_.draw_layer(out, cd(slot), 0.0f, 1.0f, back ? x - kBrowseFar + moved : x + kBrowseFar - moved, y);
          cds_.draw_layer(out, cd(slot + 2), 0.0f, 1.0f, back ? x + moved : x - moved, y);
        }
      }
    } else {
      for (std::size_t slot = 0; slot < 2; ++slot) cds_.draw_layer(out, cd(slot), 0.0f, 1.0f, kSlotPos[slot][0], kSlotPos[slot][1]);
      music_.draw(out, static_cast<float>(0xa50), 1.0f);
      draw_levels(out, 2);
    }
    music_.draw(out, static_cast<float>(f % 0x2d + 0x834), 1.0f);
  }
  draw_time(out);
  draw_icons(out);
  const int p = session_.players;
  hud_.draw(out, coins_, CreditHud::Screen::kSelect, (p & 1) != 0, (p & 2) != 0, false, frames_60_, font_mode());
}

void SelectScreen::draw(DrawList& out) const {
  switch (phase_) {
    case Phase::kMode: draw_mode(out); break;
    case Phase::kMusic: draw_music(out); break;
    // The screen clears to black before the title is copied in.
    case Phase::kWaitTitle: break;
    case Phase::kTitle:
    case Phase::kDone:
      for (const TitleQuad& q : title_) {
        if (q.texture.valid()) {
          emit_quad(out, q.texture, q.x, q.y, q.w, q.h, q.u0, q.v0, q.u1, q.v1, kIdentity, {1, 1, 1, 1}, 0);
        }
      }
      break;
    default: break;
  }
}

HelpScreen::HelpScreen(const Bga& bga, const Assets& assets, const CoinBox& coins, int players)
    : coins_(coins), bga_(bga, assets, missing_), hud_(assets), players_(players) {}

void HelpScreen::press_center(int player) {
  if (player >= 0 && player < 2) pressed_[static_cast<std::size_t>(player)] = true;
}

void HelpScreen::step() {
  if (ticks_++ % kStepsPer60 == 0) run_frame();
}

void HelpScreen::run_frame() {
  // 2nd: about 22 seconds, or the center
  // panel of a player who is in; then it fades out by 0.02 per frame.
  ++timer_;
  ++frame_;
  if (timer_ > 0x527 && state_ == 0) state_ = 1;
  const bool skip = ((players_ & 1) && pressed_[0]) || ((players_ & 2) && pressed_[1]);
  if (skip && state_ == 0) {
    state_ = 1;
    sounds_.play(sfx::kStart, 1);
  }
  pressed_ = {};
  if (state_ == 1) {
    brightness_ -= 0.02f;
    if (brightness_ <= 0.0f) state_ = 2;
  }
}

void HelpScreen::draw(DrawList& out) const {
  bga_.draw(out, static_cast<float>(timer_), std::max(0.0f, brightness_));
  // The credits only show after the first 10 frames.
  if (timer_ > 10) hud_.draw(out, coins_, CreditHud::Screen::kHelp, (players_ & 1) != 0, (players_ & 2) != 0, false, frame_);
}

// 2nd (after DANCE GRADE): does the credit end? Letters are 1 S to 6 F, 0 for a
// side nobody played; joined are the players of the game.
std::uint32_t mode_flag(const SelectSession& session) {
  // EVENT takes the flag of the page it chose from, the rest their own.
  if (session.mode == kModeEvent) {
    constexpr std::array<std::uint32_t, 4> kByList = {0, 4, 0x800, 0x804};
    return kByList[static_cast<std::size_t>(std::clamp(session.browse_list, 0, 3))];
  }
  switch (session.mode) {
    case kModeDouble: return 4;
    case kModeNonstop: return 0x800;
    case kModeBattle: return 0x400;
    case kModeRemixDouble: return 0x804;
    default: return 0;
  }
}

int play_players(const SelectSession& session) {
  // EVENT's Double plays on player 1 alone.
  if (session.mode == kModeEvent && mode_flag(session) == 4) return 1;
  return session.players & 3;
}

bool credit_ends(int game_mode, int stage_number, SelectSession& session, std::array<int, 2> letter, int joined,
                 int battle_stages) {
  const int stage = session.stage;
  const int mode = session.mode;
  // Double (flag 4, also in REMIXDB) is play type 4; REMIX is flag 0x800.
  const bool double_type = mode == kModeDouble || mode == kModeRemixDouble;
  const bool remix = mode == kModeNonstop || mode == kModeRemixDouble;
  const bool battle = mode == kModeBattle;
  const bool p1 = (joined & 1) != 0;
  const bool p2 = (joined & 2) != 0;
  constexpr int kRemixStages = 2;   // Forced to 2
  constexpr int kDoubleStages = 3;  // Forced to 3
  if (game_mode == 1) return true;
  // Double: an S on the third stage earns the extra stage.
  if (double_type && !remix && stage == kDoubleStages && ((letter[0] <= 1 && p1) || (letter[1] <= 1 && p2))) {
    session.extra_stage = true;
  }
  // BATTLE STAGE NUMBER. Before it, the game never reaches DANCE GRADE: Battle goes on.
  if (battle) return stage >= battle_stages;
  if (remix && stage == kRemixStages) return true;
  if (double_type) {
    if ((letter[0] == 6 && p1) || (letter[1] == 6 && p2)) return true;
    if (stage == kDoubleStages && !session.extra_stage) return true;
    if (stage == kDoubleStages + 1 && session.extra_stage) return true;
    return false;
  }
  if (letter[0] == 6 && !p2) return true;
  if (letter[1] == 6 && !p1) return true;
  if (letter[0] == 6 && letter[1] == 6) return true;
  return stage == stage_number;
}

void request_select_assets(const Bga& mode_bga, const Bga& music_bga, const Bga& cd_bga, const Bga& help_bga, Assets& assets) {
  request_song_assets(mode_bga, assets);
  request_song_assets(music_bga, assets);
  request_song_assets(cd_bga, assets);
  request_song_assets(help_bga, assets);
}

}  // namespace piu
