// Credit counter and on-screen legends such as "press start" and "insert coin".

#pragma once

#include <string>
#include <vector>

#include "core/assets.h"
#include "core/coins.h"
#include "core/draw_list.h"

namespace piu {

// Credit counter and the legends around it.
class CreditHud {
 public:
  // The screen the original is in, which decides the legends.
  enum class Screen { kTitle, kSelect, kHelp, kPlay, kDemo };

  CreditHud() = default;
  explicit CreditHud(const Assets& assets);

  // p1 and p2 say who is playing. frame counts up once per 1/60 s. font_mode is the mode
  // the text font is left in, which FREE PLAY is written with: 1 from the title
  // screen on, 2 from the first song on; 0 picks it from the screen.
  void draw(DrawList& out, const CoinBox& coins, Screen screen, bool p1, bool p2, bool double_play, int frame,
            int font_mode = 0) const;
  // Text in the font of hfont1, mode 1 (8 x 8, 7 apart) or mode 2 (8 x 16).
  void draw_text(DrawList& out, float x, float y, const std::string& text, Color color, int font_mode) const;
  // One sprite of gamescr.spr, with its corner at x, y.
  void draw_sprite_at(DrawList& out, int id, float x, float y) const { sprite_at(out, id, x, y); }
  // One sprite of gamescr.spr at its own place, moved by dx, dy.
  void draw_sprite_moved(DrawList& out, int id, float dx, float dy) const {
    sprite(out, id, dx, dy, {1.0f, 1.0f, 1.0f, 1.0f});
  }

 private:
  struct Quad {
    Texture texture;
    float x, y, w, h, u0, v0, u1, v1;
  };

  void sprite(DrawList& out, int id, float dx, float dy, Color color) const;
  void sprite_at(DrawList& out, int id, float x, float y) const;
  void credit_text(DrawList& out, const CoinBox& coins) const;

  std::vector<Quad> quads_;
  Texture digits_;
  Texture font_;
};

}  // namespace piu
