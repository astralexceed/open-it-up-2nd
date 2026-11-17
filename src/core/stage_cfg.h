// The table of modes, stages and songs.

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace piu {

struct StageTrack {
  std::string bga;
  std::string title;
};

struct StageSong {
  int level = 0;
  int cd_id = 0;
  std::string p1_step;
  std::string p2_step;
  // 2nd: one name per song; the game adds "_1.stf", "_2.stf" or "_db.stf".
  std::string name;
};

struct StageMode {
  std::string name;
  std::vector<std::vector<StageSong>> stages;
};

// stage.cfg, the song table of the game. The 1st lists both charts of a song;
// the 2nd lists one name (SINGLE, DOUBLE, REMIX, REMIXDB, HIDDEN, in that order).
struct StageConfig {
  // CD track = CD_ID + offset: the full song, and its short preview clip.
  int cd_offset = 0;
  int cd_preview_offset = 0;
  // 2nd (OFFSET's last two numbers): how many songs the two-CD list
  // of Battle and the secret mode runs through, and how many in EVENT.
  int browse_count = 0;
  int event_browse_count = 0;
  std::vector<StageTrack> tracks;
  std::vector<StageMode> modes;
};

std::optional<StageConfig> parse_stage_cfg(std::string_view text);

}  // namespace piu
