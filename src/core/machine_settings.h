// The operator settings saved by the service menu.

#pragma once

#include <array>

namespace piu {

// 2nd: the settings block of the EEPROM. The service menu edits it; the game reads
// and checks it, and writes it back.
struct MachineSettings {
  int game_mode = 0;         // 0 NORMAL, 1 EVENT.
  int difficulty = 1;        // 0 EASY, 1 NORMAL, 2 HARD; picks the judge windows.
  // The saved value minus 1: STAGE BREAK 1 to STAGE NUMBER, 2 by default; the first stage
  // on which the life bar can run out.
  int stage_break = 1;
  int show_help = 1;         // 0 Off, 1 On.
  int demo_sound = 0;        // 0 Off, 1 On.
  // Coins per credit, 1 to 10; 0 is FREE PLAY.
  int coins_per_credit = 5;
  int stage_number = 4;      // 3 to 5.
  int battle_stages = 2;     // BATTLE STAGE NUMBER, 1 to 3.
  int language = 0;          // 0 KOREA, 1 ENGLISH, 2 CHINA.
  int debug = 0;             // 0 Off, 1 Print, 2 Print & Auto Perfect.
  // The CLEAR CONDITION counters, up to 200.
  std::array<int, 2> clear_counters{};

  // DEFAULT SETTING of GAME OPTION. The coins and the counters stay.
  void restore_game_defaults() {
    game_mode = 0;
    show_help = 1;
    stage_break = 1;
    difficulty = 1;
    demo_sound = 0;
    debug = 0;
    stage_number = 4;
    battle_stages = 2;
    language = 0;
  }

  // What it checks when it reads the EEPROM. Anything else out of range stays.
  bool valid() const {
    return coins_per_credit >= 0 && coins_per_credit <= 10 && difficulty >= 0 && difficulty <= 2 && show_help >= 0 &&
           show_help <= 1 && stage_break >= 0 && stage_break <= 4 && stage_number >= 1 && stage_number <= 5 &&
           clear_counters[0] >= 0 && clear_counters[0] <= 250 && clear_counters[1] >= 0 && clear_counters[1] <= 250;
  }

  // When the check fails: everything back to the factory values.
  void reset() {
    restore_game_defaults();
    clear_counters = {};
    coins_per_credit = 5;
  }

  // The order the platforms save them in.
  static constexpr int kCount = 12;
  std::array<int, kCount> values() const {
    return {game_mode, difficulty, stage_break, show_help, demo_sound, coins_per_credit,
            stage_number, battle_stages, language, debug, clear_counters[0], clear_counters[1]};
  }
  void set_values(const std::array<int, kCount>& v) {
    game_mode = v[0];
    difficulty = v[1];
    stage_break = v[2];
    show_help = v[3];
    demo_sound = v[4];
    coins_per_credit = v[5];
    stage_number = v[6];
    battle_stages = v[7];
    language = v[8];
    debug = v[9];
    clear_counters = {v[10], v[11]};
  }
};

}  // namespace piu
