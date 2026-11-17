// Draws the credit counter and its legends.

#include "core/credit_hud.h"

#include <algorithm>
#include <string>

#include "core/bga_player.h"

namespace piu {
namespace {

// 2nd: GAMESCR.SPR has 115 pieces; the legends moved to 0x18-0x21.
constexpr std::size_t kSpriteCount = 115;
constexpr float kPulseStep = 1.0f / 30.0f;
constexpr Color kWhite = {1.0f, 1.0f, 1.0f, 1.0f};

constexpr int kEventSprite = 0x18;
constexpr int kPleaseWaitP1 = 0x19;
constexpr int kPleaseWaitP2 = 0x1a;
constexpr int kPressRight = 0x1b;
constexpr int kPressLeft = 0x1c;
constexpr int kCloseParen = 0x1d;
constexpr int kSlash = 0x1e;
constexpr int kOpenParen = 0x1f;
constexpr int kCreditLabel = 0x20;
constexpr int kInsertCoin = 0x21;
constexpr float kPressOffsetX = 0x28;
constexpr float kPressOffsetY = 0x5a;
constexpr float kInsertCoinOffset = 0xb4;

}  // namespace

CreditHud::CreditHud(const Assets& assets) {
  if (const Texture* texture = assets.texture("dec2")) digits_ = *texture;
  if (const Texture* texture = assets.texture("hfont1")) font_ = *texture;
  const Sprite* set = assets.sprite("gamescr.spr");
  if (set == nullptr) return;
  const std::size_t count = std::min(set->quads.size(), kSpriteCount);
  for (std::size_t i = 0; i < count; ++i) {
    const SpriteQuad& q = set->quads[i];
    const Texture* texture = assets.texture(q.texture);
    quads_.push_back({texture != nullptr ? *texture : Texture{}, q.x, q.y, q.w, q.h, q.u0, q.v0, q.u1, q.v1});
  }
}

void CreditHud::sprite(DrawList& out, int id, float dx, float dy, Color color) const {
  const auto index = static_cast<std::size_t>(id);
  if (index >= quads_.size() || !quads_[index].texture.valid()) return;
  const Quad& q = quads_[index];
  emit_quad(out, q.texture, q.x + dx, q.y + dy, q.w, q.h, q.u0, q.v0, q.u1, q.v1, kIdentity, color, 0);
}

void CreditHud::sprite_at(DrawList& out, int id, float x, float y) const {
  const auto index = static_cast<std::size_t>(id);
  if (index >= quads_.size() || !quads_[index].texture.valid()) return;
  const Quad& q = quads_[index];
  emit_quad(out, q.texture, x, y, q.w, q.h, q.u0, q.v0, q.u1, q.v1, kIdentity, kWhite, 0);
}

void CreditHud::credit_text(DrawList& out, const CoinBox& coins) const {
  // Label and digits are centered as one group.
  const std::string text = coins.text();
  const int total = static_cast<int>(text.size()) * 12 + 90;
  const int start = 320 - total / 2;
  sprite_at(out, kCreditLabel, static_cast<float>(start), 428.0f);

  float x = static_cast<float>(start + 90);
  for (char c : text) {
    if (c == '/') {
      sprite_at(out, kSlash, x, 424.0f);
    } else if (c == '(') {
      sprite_at(out, kOpenParen, x, 423.0f);
    } else if (c == ')') {
      sprite_at(out, kCloseParen, x, 423.0f);
    } else if (digits_.valid()) {
      const int frame = static_cast<int>(c) + 0x10;
      const auto u0 = static_cast<float>(16 * (frame % 16));
      const auto v0 = static_cast<float>(32 * (frame / 16));
      emit_quad(out, digits_, x, 430.0f, 15.0f, 31.0f, u0, v0, u0 + 15.0f, v0 + 31.0f, kIdentity, kWhite, 0);
    }
    x += 12.0f;
  }
}

void CreditHud::draw_text(DrawList& out, float x, float y, const std::string& text, Color color, int font_mode) const {
  if (!font_.valid()) return;
  const bool small = font_mode == 1;
  // Mode 1: cell c + 0x380 of a 32 x 32 grid, 7 apart, lowercase 1 lower.
  // Mode 2: cell c of a 32 x 16 grid, 8 x 16, 8 apart.
  const float cell_w = static_cast<float>(font_.width) / 32.0f;
  const float cell_h = static_cast<float>(font_.height) / (small ? 32.0f : 16.0f);
  for (char c : text) {
    const auto code = static_cast<unsigned char>(c);
    const int index = small ? 0x380 + code : code;
    float u0 = static_cast<float>(index % 32) * cell_w;
    float v0 = static_cast<float>(index / 32) * cell_h;
    float u1 = u0 + cell_w;
    float v1 = v0 + cell_h;
    inset_texels(u0, u1);
    inset_texels(v0, v1);
    const float drop = small && code > 0x60 && code < 0x7b ? 1.0f : 0.0f;
    const float w = 8.0f;
    const float h = small ? 8.0f : 16.0f;
    const auto tw = static_cast<float>(font_.width);
    const auto th = static_cast<float>(font_.height);
    out.quad(font_.id, {x, y + drop, u0 / tw, v0 / th, color}, {x + w, y + drop, u1 / tw, v0 / th, color},
             {x + w, y + drop + h, u1 / tw, v1 / th, color}, {x, y + drop + h, u0 / tw, v1 / th, color});
    x += small ? 7.0f : 8.0f;
  }
}

void CreditHud::draw(DrawList& out, const CoinBox& coins, Screen screen, bool p1, bool p2, bool double_play,
                     int frame, int font_mode) const {
  if (font_mode == 0) font_mode = screen == Screen::kPlay || screen == Screen::kDemo ? 2 : 1;
  if (coins.event_mode()) {
    // GAME MODE = EVENT: piece 0x18, except during the game (state 6).
    if (screen != Screen::kPlay) sprite(out, kEventSprite, 0.0f, 0.0f, kWhite);
  } else if (coins.free_play()) {
    // FREE PLAY: black one pixel down and right, then white, from x = 320.
    draw_text(out, 321.0f, 428.0f, "FREE PLAY", {0.0f, 0.0f, 0.0f, 1.0f}, font_mode);
    draw_text(out, 320.0f, 427.0f, "FREE PLAY", kWhite, font_mode);
  } else {
    credit_text(out, coins);
  }

  const int phase = frame % 60;
  const float pulse = std::min(1.0f, phase < 16 ? 1.0f - static_cast<float>(phase + 10) * kPulseStep
                                                 : static_cast<float>(phase - 10) * kPulseStep);
  const Color pulsing = {1.0f, 1.0f, 1.0f, pulse};
  // With EVENT or FREE PLAY the original never computes the credits it tests here and
  // reads whatever the stack holds; the port takes them as credit.
  const bool has_credit = coins.credits() > 0 || coins.free_play() || coins.event_mode();

  if (has_credit && (screen == Screen::kTitle || (screen == Screen::kSelect && !double_play))) {
    if (!p1) sprite(out, kPressLeft, -kPressOffsetX, kPressOffsetY, pulsing);
    if (!p2) sprite(out, kPressRight, kPressOffsetX, kPressOffsetY, pulsing);
  }
  if (has_credit && screen == Screen::kSelect && double_play && p1 != p2) {
    if (p1) sprite(out, kPleaseWaitP1, kPressOffsetX, kPressOffsetY, pulsing);
    else sprite(out, kPleaseWaitP2, -kPressOffsetX, kPressOffsetY, pulsing);
  }
  if (has_credit && screen == Screen::kPlay && !double_play && p1 != p2) {
    sprite(out, p1 ? kPleaseWaitP1 : kPleaseWaitP2, 0.0f, 0.0f, pulsing);
  }
  // 2nd: INSERT COIN only waits for a machine with no coins and a free side.
  if (coins.coins() == 0 && !(p1 && p2) && phase > 15) {
    const float offset = p1 ? kInsertCoinOffset : p2 ? -kInsertCoinOffset : 0.0f;
    sprite(out, kInsertCoin, offset, 0.0f, kWhite);
  }
}

}  // namespace piu
