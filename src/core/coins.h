// Coin and credit counter.

#pragma once

#include <algorithm>
#include <string>

#include "core/sound.h"

namespace piu {

// The coin counter of the machine (+0 coins, +4 coins per credit).
// FREE PLAY is 0 coins per credit; EVENT is GAME MODE = 1.
class CoinBox {
 public:
  void configure(int coins_per_credit, bool event_mode) {
    coins_per_credit_ = std::clamp(coins_per_credit, 0, 10);
    event_ = event_mode;
  }

  // A coin. On FREE PLAY it is not even counted, and makes no sound.
  void insert() {
    if (!free_play()) ++coins_;
  }
  // The coin that completes a credit plays 0x15, the others 0. -1: no sound.
  int next_coin_sound() const {
    if (free_play()) return -1;
    return coins_ % coins_per_credit_ == coins_per_credit_ - 1 ? sfx::kCredit : sfx::kCoin;
  }
  // Free credits, worth the coins of a credit each.
  void add_credits(int credits) { coins_ += credits * coins_per_credit_; }
  // The count lives only in RAM, outside the EEPROM: turning the machine off loses it.
  void reset() { coins_ = 0; }

  // FREE PLAY, or any coin at all (it skips the logo, the intro and the demo).
  bool has_coins() const { return free_play() || coins_ != 0; }
  // Enough for this many credits (at least one).
  bool can_start(int credits_needed) const {
    return free_play() || coins_ >= std::max(1, credits_needed) * coins_per_credit_;
  }
  // One credit.
  bool can_afford_one() const { return free_play() || coins_ >= coins_per_credit_; }

  // Charges one credit. FREE PLAY and EVENT never charge (and always say yes).
  bool consume() {
    if (free_play() || event_) return true;
    if (coins_ < coins_per_credit_) return false;
    coins_ -= coins_per_credit_;
    return true;
  }

  bool free_play() const { return coins_per_credit_ == 0; }
  bool event_mode() const { return event_; }
  int coins() const { return coins_; }
  int coins_per_credit() const { return coins_per_credit_; }
  int credits() const { return free_play() ? 0 : coins_ / coins_per_credit_; }

  // "3" or, with coins pending toward the next credit, "3(2/5)".
  std::string text() const {
    if (free_play()) return "FREE PLAY";
    const int pending = coins_ % coins_per_credit_;
    std::string out = std::to_string(credits());
    if (coins_per_credit_ > 1 && pending != 0) {
      out += "(" + std::to_string(pending) + "/" + std::to_string(coins_per_credit_) + ")";
    }
    return out;
  }

 private:
  int coins_ = 0;
  int coins_per_credit_ = 5;
  bool event_ = false;
};

}  // namespace piu
