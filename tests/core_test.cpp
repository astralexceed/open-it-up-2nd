// Tests of the game rules, screens and file formats. Needs no game data.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/key_map_screen.h"
#include "core/ui_atlas.h"
#include "core/calibration_screen.h"
#include "core/frame_limiter.h"
#include "core/assets.h"
#include "core/clock.h"
#include "core/dancer.h"
#include "core/game.h"
#include "core/json.h"
#include "core/png.h"
#include "core/attract.h"
#include "core/results.h"
#include "core/select_screen.h"
#include "core/service_menu.h"
#include "core/stage_cfg.h"
#include "core/scene.h"
#include "core/song_data.h"
#include "core/sound.h"
#include "extractor/formats.h"

namespace {

int failures = 0;

void check(bool condition, const char* name) {
  if (!condition) {
    std::printf("FALLA: %s\n", name);
    ++failures;
  }
}

bool near(double a, double b, double tolerance) { return std::fabs(a - b) <= tolerance; }

piu::GameOptions options_none() { return {}; }
piu::GameOptions double_options() {
  piu::GameOptions options;
  options.double_play = true;
  return options;
}

piu::Assets arrow_assets() {
  piu::Assets assets;
  for (const char* name : {"arrow01", "arrow02", "arrow03", "arrow04", "arrow05", "arrow06", "dec2", "dec4", "level", "white"}) {
    assets.set_texture(name, {1, 256, 256});
  }
  std::string hud = "TYPE TILE\n";
  // 2nd: GAMESCR.SPR has 115 pieces.
  for (int i = 0; i < 115; ++i) hud += "T arrow01.tga 100 100 50 50 0 0 50 50\n";
  assets.set_sprite("gamescr", hud);
  return assets;
}

// With row_seconds = 0.25 at 1x, y = (time - now) * 120 + 35.
piu::Chart chart_with_rows(std::initializer_list<std::pair<double, int>> rows) {
  piu::Chart chart;
  chart.first_row_s = 0.0;
  chart.row_seconds = 0.25;
  for (const auto& [time, mask] : rows) {
    piu::ChartRow row;
    row.index = static_cast<int>(std::lround(time / chart.row_seconds));
    row.time = time;
    row.mask = {static_cast<std::uint16_t>(mask), 0};
    chart.rows.push_back(row);
  }
  return chart;
}

// Logic frames run every 4 ticks, so at 1x a row only reaches odd y values (battle).
std::int64_t tick_for_y(double time, int y) {
  return std::llround((time - (y - 35) / 120.0) * 60.0) * 4;
}

// 2nd: with row_seconds = 0.25 (120 BPM, 2 rows per beat) a row is 60 steps apart. The
// original rounds toward zero with the single-precision 1/60 and 0.01, so T = 59 and the
// chart starts at step -239: the window opens 29 steps before the row, and counter c of
// row r is step 60 r - 29 + c.
std::int64_t tick_at(double time, int counter) {
  return std::llround(time / 0.25) * 60 - 29 + counter;
}
// The step after the next row's window opens: an untouched row is a Miss by then.
std::int64_t tick_after(double time) { return tick_at(time + 0.25, 1) + 1; }
// EASY windows (the default DIFFICULTY of GameOptions) for T = 59: Perfect 18-40,
// Great 4-54, Good 3-55; the rest of the window is Bad.
constexpr int kPerfectAt = 30;
constexpr int kGreatAt = 10;
constexpr int kGoodAt = 3;
constexpr int kBadAt = 2;

piu::Game make_game(piu::Chart chart, int margin = 0) {
  piu::GameOptions options;
  options.margin = margin;
  return piu::Game(std::move(chart), piu::Bga{}, piu::Bga{}, arrow_assets(), options);
}

void run_until(piu::Game& game, std::int64_t& tick, std::int64_t target) {
  for (; tick < target; ++tick) game.step();
}

void tap(piu::Game& game, std::int64_t& tick, int panel, std::int64_t at) {
  game.queue_input({at, panel, true});
  game.queue_input({at, panel, false});
  run_until(game, tick, at + 1);
}

void test_clock_has_no_drift() {
  piu::FixedClock clock;
  clock.start(1000.0, 0.0);
  std::int64_t total = 0;
  double now = 1000.0;
  for (int i = 0; i < 360000; ++i) {
    now += 1000.0 / 144.0;
    total += clock.advance(now);
  }
  check(total == 600000, "2500 s a 144 FPS deben dar 600000 pasos exactos");
  check(clock.alpha() >= 0.0 && clock.alpha() <= 1.0, "alpha dentro de rango");
}

void test_clock_skips_suspended_time() {
  piu::FixedClock clock;
  clock.start(0.0, 0.0);
  clock.advance(0.0);
  check(clock.advance(60000.0) == piu::FixedClock::kMaxCatchUp, "una pausa larga no se reproduce");
  check(clock.advance(60000.0 + 100.0) == 24, "después sigue a velocidad normal");
}

void test_clock_follows_audio() {
  piu::FixedClock clock;
  clock.start(0.0, 0.0);
  clock.resync(1000.0, 1500.0);
  check(clock.advance(1000.0, piu::FixedClock::kNoCatchUpLimit) == 360, "salta si el audio se adelanta mucho");
  for (int i = 1; i <= 600; ++i) {
    const double now = 1000.0 + i * 10.0;
    clock.resync(now, now + 500.0 + 20.0);
    clock.advance(now, piu::FixedClock::kNoCatchUpLimit);
  }
  check(std::llabs(clock.ticks() - std::llround(7520 * 0.24)) <= 1, "corrige poco a poco un desfase pequeño");
}

void test_json() {
  const auto value = piu::Json::parse(R"({"a":[1,-2.5e1,true,null],"b":"x\"é😀"})");
  check(value.has_value(), "JSON válido");
  check(near(value->find("a")->items()[1].number(), -25.0, 1e-9), "número exponencial");
  check(value->find("b")->string() == "x\"\xC3\xA9\xF0\x9F\x98\x80", "escapes y UTF-8");
  check(!piu::Json::parse("{\"a\":}").has_value(), "JSON roto se rechaza");
  check(!piu::Json::parse("[1,2").has_value(), "arreglo sin cerrar se rechaza");
  check(!piu::Json::parse(std::string(200, '[')).has_value(), "profundidad limitada");
}

void test_chart_parse() {
  const auto chart = piu::parse_chart(
      R"({"first_row_time_s":1.5,"row_seconds":0.25,"steps":[
      {"row":0,"time_s":1.5,"pad_left":"10001","pad_right":"00000"},
      {"row":1,"time_s":1.75,"pad_left":"00000","pad_right":"00000"},
      {"row":2,"time_s":2.0,"pad_left":"00000","pad_right":"01000"}]})");
  check(chart.has_value(), "chart válido");
  check(chart->rows.size() == 2, "las filas vacías no se guardan");
  check(chart->rows[0].mask[0] == 0b10001, "paneles izquierdos");
  check(chart->rows[1].mask[1] == 0b00010, "paneles derechos");
  check(!piu::parse_chart(R"({"steps":[]})").has_value(), "chart sin tiempo se rechaza");
  // A library extracted with the old 0.035 s plays with the 2nd's measured delay.
  const auto old = piu::parse_chart(
      R"({"strt":100,"first_row_time_s":1.035,"row_seconds":0.25,"steps":[
      {"row":2,"time_s":1.535,"pad_left":"10001","pad_right":"00000"}]})");
  check(old.has_value() && std::abs(old->first_row_s - (1.0 + piu::kAudioDelaySeconds)) < 1e-9, "retraso medido de la 2nd");
  check(old.has_value() && std::abs(old->rows[0].time - (1.5 + piu::kAudioDelaySeconds)) < 1e-9, "filas con el retraso medido");
}

void test_bga_pose() {
  std::vector<piu::BgaKey> keys(3);
  keys[0] = {10, 0, 0, 0, 0, 1, 0, 1, 1, 1, 1, true};
  keys[1] = {20, 10, 0, 0, 0, 1, 0, 1, 1, 1, 1, false};
  keys[2] = {30, 20, 0, 0, 0, 1, 0, 1, 1, 1, 1, true};
  check(!piu::bga_pose(keys, 9.9f).has_value(), "antes de la primera clave no se dibuja");
  check(piu::bga_pose(keys, 10.0f).has_value(), "se dibuja en la primera clave");
  const auto middle = piu::bga_pose(keys, 15.0f);
  check(middle && near(middle->fraction, 0.5, 1e-6) && middle->from == &keys[0], "interpola");
  check(!piu::bga_pose(keys, 25.0f).has_value(), "visible = 0 oculta el tramo siguiente");
  check(!piu::bga_pose(keys, 30.5f).has_value(), "después de la última clave no se dibuja");
}

void test_sprite_and_asset_names() {
  const piu::Sprite sprite = piu::parse_sprite("TYPE PATTERN 2 3 4\r\nT Foo.tga 1 2 3 4 5 6 7 8\r\nT x\n");
  check(sprite.type == piu::SpriteType::kPattern, "tipo");
  check(sprite.pattern_step == 2 && sprite.columns == 3 && sprite.rows == 4, "parámetros");
  check(sprite.quads.size() == 1 && sprite.quads[0].texture == "Foo.tga" && sprite.quads[0].v1 == 8.0f, "cuadro");
  check(piu::asset_key(" DIR\\Sub/Arrow01.TGA ") == "arrow01", "nombre normalizado");
  check(piu::has_extension("a.SPR ", "spr") && !piu::has_extension("spr", "spr"), "extensión");

  piu::Assets assets;
  assets.request_texture("a.png");
  assets.request_texture("A.tga");
  check(*assets.next_request() == "tex:a", "primera petición");
  check(!assets.next_request().has_value(), "no se repiten peticiones");
  assets.mark_texture_missing("a");
  check(assets.texture("a") == nullptr, "textura faltante");
}

void test_second_gameplay_rules() {
  // One judgment per row: a later, better press changes nothing.
  {
    piu::Game game = make_game(chart_with_rows({{1.0, 1}}));
    std::int64_t tick = 0;
    tap(game, tick, 0, tick_at(1.0, kBadAt));
    tap(game, tick, 0, tick_at(1.0, kPerfectAt));
    check(game.stats(0).tally[3] == 1 && game.stats(0).tally[0] == 0, "una sola calificación por fila");
  }
  // The demo steps 2 steps after the window opens, before the row.
  {
    piu::GameOptions options;
    options.demo = true;
    piu::Game game(chart_with_rows({{1.0, 1}}), piu::Bga{}, piu::Bga{}, arrow_assets(), options);
    std::int64_t tick = 0;
    run_until(game, tick, tick_at(1.0, 2));
    check(game.stats(0).last == piu::Judgment::kNone, "el demo todavía no pisa");
    run_until(game, tick, tick_at(1.0, 2) + 1);
    check(game.stats(0).last != piu::Judgment::kNone, "el demo pisa con el contador en 2");
  }
  // y = row x spacing - scroll + 35: at the row's own time the arrow is on the receptors.
  // Row 4 is at step 241: the chart starts at step -239 (see tick_at).
  {
    piu::Game game = make_game(chart_with_rows({{1.0, 1}}));
    std::int64_t tick = 0;
    run_until(game, tick, 241);
    piu::DrawList list;
    game.draw(list, 0.0);
    bool found = false;
    for (const piu::Vertex& v : list.vertices()) found = found || (near(v.y, 35.0, 1e-3) && near(v.x, 32.0, 1e-3));
    check(found, "la flecha llega a y = 35 en su tiempo");
  }
  // Read literally, both players' letter adds player 2's best combo.
  {
    piu::Chart chart;
    chart.row_seconds = 0.25;
    for (int i = 0; i < 20; ++i) {
      piu::ChartRow row;
      row.index = 4 + 4 * i;
      row.time = 1.0 + i;
      row.mask = {1, 1};
      chart.rows.push_back(row);
    }
    piu::Game game(std::move(chart), piu::Bga{}, piu::Bga{}, arrow_assets(), options_none());
    std::int64_t tick = 0;
    for (int i = 0; i < 20; ++i) {
      // Player 1: Great, then Good on every other row up to 16: 11 Perfect, best combo 3.
      const int counter = i == 0 ? kGreatAt : (i % 2 == 0 && i <= 16) ? kGoodAt : kPerfectAt;
      game.queue_input({tick_at(1.0 + i, counter), 0, true});
      game.queue_input({tick_at(1.0 + i, kPerfectAt), 5, true});
      run_until(game, tick, tick_at(1.0 + i, kPerfectAt) + 1);
    }
    check(game.stats(0).max_combo == 3 && game.stats(1).max_combo == 20, "combos de cada jugador");
    // With its own combo: (11.9 + 0.09) / 20 < 0.6, F. With player 2's: (11.9 + 0.6) / 20, D.
    check(game.grade(0) == 'D', "J1 suma el combo de J2");
  }
}

void test_auto_play() {
  // AUTO PLAY (port option): each row stepped on its own time (counter 30 with T = 59), all of
  // them Perfect; the player's own steps judge nothing.
  piu::GameOptions options;
  options.auto_play = true;
  piu::Game game(chart_with_rows({{1.0, 1}, {2.0, 4}, {3.0, 0x11}}), piu::Bga{}, piu::Bga{}, arrow_assets(), options);
  std::int64_t tick = 0;
  tap(game, tick, 0, tick_at(1.0, kBadAt));
  run_until(game, tick, tick_at(1.0, kPerfectAt));
  check(game.stats(0).last == piu::Judgment::kNone, "AUTO PLAY: nada antes del tiempo de la fila");
  run_until(game, tick, tick_at(1.0, kPerfectAt) + 1);
  check(game.stats(0).last == piu::Judgment::kPerfect, "AUTO PLAY: Perfect en el tiempo de la fila");
  run_until(game, tick, tick_after(3.0));
  check(game.stats(0).tally[0] == 3 && game.stats(0).tally[3] == 0 && game.stats(0).tally[4] == 0,
        "AUTO PLAY: todas las filas en Perfect");
}

void test_row_zero_and_counts() {
  // 404fc: the step the chart starts opens the judge row's window (row 0), counter 1 on
  // the row's own time; with T = 59 the judge row moves on 31 steps later.
  {
    piu::Game game = make_game(chart_with_rows({{0.0, 1}, {1.0, 1}}));
    std::int64_t tick = 0;
    tap(game, tick, 0, 20);
    check(game.stats(0).last == piu::Judgment::kPerfect, "la fila 0 se puede pisar");
  }
  {
    piu::Game game = make_game(chart_with_rows({{0.0, 1}, {1.0, 1}}));
    std::int64_t tick = 0;
    run_until(game, tick, tick_after(0.0));
    check(game.stats(0).tally[4] == 1, "la fila 0 sin pisar es Miss");
  }
  // 3f5ec leaves the last row with steps out of the counts, and they go to the machine
  // for the next song's grace row.
  {
    piu::ChartCounts counts{77, 88};
    piu::GameOptions options;
    options.chart_counts = &counts;
    piu::Game game(chart_with_rows({{1.0, 1}, {2.0, 1}, {3.0, 1}, {4.0, 1}}), piu::Bga{}, piu::Bga{}, arrow_assets(), options);
    check(counts.first_side == 3 && counts.any == 3, "conteos sin la última fila");
  }
}

void test_each_judgment_band() {
  // 2nd: the window counter decides the result, one judgment per row.
  struct Case {
    int counter;
    piu::Judgment expected;
    int points;
  };
  const Case cases[] = {{kPerfectAt, piu::Judgment::kPerfect, 1000},
                        {kGreatAt, piu::Judgment::kGreat, 500},
                        {kGoodAt, piu::Judgment::kGood, 100},
                        {kBadAt, piu::Judgment::kPressMiss, 0}};
  for (const Case& c : cases) {
    piu::Game game = make_game(chart_with_rows({{1.0, 1}}));
    std::int64_t tick = 0;
    tap(game, tick, 0, tick_at(1.0, c.counter));
    check(game.stats(0).last == c.expected, "banda de calificación");
    check(game.stats(0).points == c.points, "puntos de la banda");
  }
}

void test_margin_changes_bands() {
  // 2nd: DIFFICULTY picks the window percentages (EASY 40/85/90, HARD 20/70/80).
  const auto play = [](int difficulty, int counter) {
    piu::GameOptions options;
    options.machine_difficulty = difficulty;
    piu::Game game(chart_with_rows({{1.0, 1}}), piu::Bga{}, piu::Bga{}, arrow_assets(), options);
    std::int64_t tick = 0;
    tap(game, tick, 0, tick_at(1.0, counter));
    return game.stats(0).last;
  };
  check(play(0, 20) == piu::Judgment::kPerfect, "contador 20 es Perfect en EASY");
  check(play(2, 20) == piu::Judgment::kGreat, "contador 20 es Great en HARD");
  check(play(1, 21) == piu::Judgment::kPerfect && play(1, 20) == piu::Judgment::kGreat, "NORMAL: Perfect de 21 a 37");
  check(play(2, 5) == piu::Judgment::kPressMiss, "contador 5 es Bad en HARD");
}

void test_late_miss() {
  piu::Game game = make_game(chart_with_rows({{1.0, 1}}));
  std::int64_t tick = 0;
  run_until(game, tick, tick_after(1.0));
  check(game.stats(0).last == piu::Judgment::kLateMiss, "pasar y = 10 sin tocar es fallo");
  check(game.stats(0).points == 0, "los puntos no bajan de cero");
}

void test_row_needs_all_panels() {
  piu::Game game = make_game(chart_with_rows({{1.0, 0b101}}));
  std::int64_t tick = 0;
  const std::int64_t at = tick_at(1.0, kPerfectAt);
  game.queue_input({at, 0, true});
  run_until(game, tick, at + 1);
  check(game.stats(0).last == piu::Judgment::kNone, "un solo panel no califica");
  game.queue_input({at + 4, 2, true});
  run_until(game, tick, at + 5);
  check(game.stats(0).last == piu::Judgment::kPerfect, "con todos los paneles sí");
}

void test_short_tap_is_not_lost() {
  piu::Game game = make_game(chart_with_rows({{1.0, 1}}));
  std::int64_t tick = 0;
  tap(game, tick, 0, tick_at(1.0, kPerfectAt));
  check(game.stats(0).last == piu::Judgment::kPerfect, "un toque dentro de un paso cuenta");
}

void test_press_expires_after_a_few_frames() {
  // 2nd: the masks clear on the step the window closes, between two rows, so a
  // press in the previous row's window does not reach the next row.
  piu::Game game = make_game(chart_with_rows({{1.0, 1}}));
  std::int64_t tick = 0;
  game.queue_input({tick_at(0.75, 50), 0, true});
  run_until(game, tick, tick_after(1.0));
  check(game.stats(0).last == piu::Judgment::kLateMiss, "una pisada anticipada ya no cuenta");
}

void test_press_counts_within_window() {
  piu::Game game = make_game(chart_with_rows({{1.0, 1}}));
  std::int64_t tick = 0;
  // Press at the start of a mask period, so it stays active for the next frames.
  game.queue_input({8, 0, true});
  run_until(game, tick, 12);
  check(game.stats(0).last == piu::Judgment::kNone, "todavía no llega la fila");
  check(game.stats(0).combo == 0, "sin combo antes de la fila");
}

void test_combo_bonus_and_miss_penalty() {
  // 2nd: combo 4 or more pays 1000 more; Miss is -1500 and four in a row -1000.
  piu::Game game = make_game(chart_with_rows({{1, 1}, {2, 1}, {3, 1}, {4, 1}, {5, 1}, {6, 1}, {7, 1}, {8, 1}, {9, 1}}));
  std::int64_t tick = 0;
  for (double time : {1.0, 2.0, 3.0, 4.0}) tap(game, tick, 0, tick_at(time, kPerfectAt));
  check(game.stats(0).combo == 4 && game.stats(0).points == 5000, "combo de 4 paga 1000 extra");
  check(game.stats(0).tally[0] == 4 && game.stats(0).max_combo == 4, "cuenta Perfect y combo máximo");
  run_until(game, tick, tick_after(5.0));
  check(game.stats(0).combo == 0 && game.stats(0).points == 3500, "Miss resta 1500");
  run_until(game, tick, tick_after(8.0));
  check(game.stats(0).points == 0, "cuatro fallos seguidos restan 1000 más y no baja de cero");
  check(game.stats(0).tally[4] == 4 && game.stats(0).max_combo == 4, "cuenta Miss y conserva el combo máximo");
}

void test_missing_assets_are_reported() {
  piu::Bga bga;
  piu::BgaLayer layer;
  layer.name = "nada.spr";
  layer.keys.push_back({0, 0, 0, 0, 0, 1, 0, 1, 1, 1, 1, true});
  bga.layers.push_back(layer);
  piu::Game with_arrows(chart_with_rows({{1.0, 1}}), bga, piu::Bga{}, arrow_assets(), options_none());
  check(with_arrows.has_arrows() && with_arrows.missing().size() == 1, "reporta el recurso faltante");

  piu::Assets empty;
  piu::Game without(chart_with_rows({{1.0, 1}}), piu::Bga{}, piu::Bga{}, empty, options_none());
  check(!without.has_arrows(), "detecta que faltan flechas");
}

void test_draw_matches_expected_geometry() {
  piu::Assets assets = arrow_assets();
  assets.set_texture("bg", {9, 640, 480});
  piu::Bga bga;
  piu::BgaLayer layer;
  layer.name = "bg.tga";  // 2nd: whole-texture layers are named .tga.
  // Rotates 90 degrees around the pivot (10, 20) at position (100, 200).
  layer.keys.push_back({0, 100, 200, 10, 20, 2, 90, 1, 1, 1, 0.5f, true});
  layer.keys.push_back({60, 100, 200, 10, 20, 2, 90, 1, 1, 1, 0.5f, true});
  bga.layers.push_back(layer);

  piu::Game game(chart_with_rows({{1.0, 1}}), bga, piu::Bga{}, assets, options_none());
  piu::DrawList list;
  game.draw(list, 0.0);
  check(!list.batches().empty() && list.batches()[0].texture == 9, "el BGA se dibuja primero");
  const piu::Vertex& origin = list.vertices()[0];
  // Matrix: pivot maps to (110, 220), (0,0) rotates around it.
  check(near(origin.x, 110 - 2 * 20, 1e-3) && near(origin.y, 220 + 2 * 10, 1e-3), "matriz de capa");
  check(near(origin.color.a, 0.5, 1e-6), "alfa de capa");
}

piu::Chart double_chart() {
  piu::Chart chart;
  chart.row_seconds = 0.25;
  piu::ChartRow row;
  row.index = 4;
  row.time = 1.0;
  row.mask = {0b00001, 0b00001};
  chart.rows.push_back(row);
  return chart;
}

void test_double_is_one_player_with_ten_columns() {
  piu::Game game(double_chart(), piu::Bga{}, piu::Bga{}, arrow_assets(), double_options());
  std::int64_t tick = 0;
  const std::int64_t at = tick_at(1.0, kPerfectAt);
  game.queue_input({at, 0, true});
  run_until(game, tick, at + 1);
  check(game.stats(0).last == piu::Judgment::kNone, "Double exige ambos tapetes");
  game.queue_input({at + 4, 5, true});
  run_until(game, tick, at + 5);
  check(game.stats(0).last == piu::Judgment::kPerfect && game.stats(0).tally[0] == 1, "una sola calificación por fila");
  check(game.uses_player(0) && !game.uses_player(1), "un solo jugador");

  piu::Game fresh(double_chart(), piu::Bga{}, piu::Bga{}, arrow_assets(), double_options());
  piu::DrawList list;
  fresh.draw(list, 0.0);
  float low = 1000.0f;
  float high = -1000.0f;
  for (std::size_t i = 0; i < 60; ++i) {
    low = std::min(low, list.vertices()[i].x);
    high = std::max(high, list.vertices()[i].x);
  }
  check(near(low, 80.0, 1e-3) && near(high, 512.0 + 69.0, 1e-3), "campo centrado de la tabla");
}

// The life bar alternates with each frame drawn, so comparisons keep the same phase.
void skip_drawn_frame(piu::Game& game) {
  piu::DrawList unused;
  game.draw(unused, 0.0);
}

void test_receptor_effects_and_judgment_text() {
  piu::Game game = make_game(chart_with_rows({{1.0, 1}}));
  std::int64_t tick = 0;
  run_until(game, tick, 4);
  piu::DrawList idle;
  game.draw(idle, 0.0);

  // A press adds the wave effect on the next frame.
  tap(game, tick, 3, 8);
  run_until(game, tick, 12);
  skip_drawn_frame(game);
  piu::DrawList pressed;
  game.draw(pressed, 0.0);
  check(pressed.vertices().size() == idle.vertices().size() + 6, "la pisada agrega la onda");

  // The effect ends after 16 frames.
  run_until(game, tick, 8 + 17 * 4);
  skip_drawn_frame(game);
  piu::DrawList ended;
  game.draw(ended, 0.0);
  check(ended.vertices().size() == idle.vertices().size(), "la onda termina");

  // A Perfect hides the arrow, shows the flash and the text.
  const std::int64_t at = tick_at(1.0, kPerfectAt);
  tap(game, tick, 0, at);
  run_until(game, tick, at + 8);
  skip_drawn_frame(game);
  piu::DrawList hit;
  game.draw(hit, 0.0);
  check(game.stats(0).last == piu::Judgment::kPerfect, "califica");
  check(hit.vertices().size() == ended.vertices().size() - 6 + 6 + 6, "destello y texto, sin la flecha");
}

void test_players_keep_separate_stats() {
  piu::Chart chart = chart_with_rows({{1.0, 1}});
  chart.rows[0].mask[1] = 1;
  piu::Game game(std::move(chart), piu::Bga{}, piu::Bga{}, arrow_assets(), options_none());
  std::int64_t tick = 0;
  tap(game, tick, 5, tick_at(1.0, kPerfectAt));
  run_until(game, tick, tick_after(1.0));
  check(game.stats(1).tally[0] == 1 && game.stats(1).points == 1000, "el jugador 2 acierta");
  check(game.stats(0).tally[4] == 1 && game.stats(0).points == 0, "el jugador 1 falla por separado");
}

void test_grades() {
  // 2nd: p = (P + 0.9 G - 0.5 B - M + 0.03 x player 2's best combo) / rows.
  struct Case {
    int perfect, great, bad;
    char expected;
  };
  const Case cases[] = {{20, 0, 0, 'S'}, {10, 10, 0, 'A'}, {18, 0, 2, 'B'},
                        {16, 0, 4, 'C'}, {15, 0, 5, 'D'}, {12, 0, 8, 'F'}};
  for (const Case& c : cases) {
    piu::Chart chart;
    chart.row_seconds = 0.25;
    for (int i = 0; i < 20; ++i) {
      piu::ChartRow row;
      row.index = 4 + 4 * i;
      row.time = 1.0 + i;
      row.mask = {1, 0};
      chart.rows.push_back(row);
    }
    piu::Game game(std::move(chart), piu::Bga{}, piu::Bga{}, arrow_assets(), options_none());
    std::int64_t tick = 0;
    for (int i = 0; i < 20; ++i) {
      const int counter = i < c.perfect ? kPerfectAt : i < c.perfect + c.great ? kGreatAt : kBadAt;
      tap(game, tick, 0, tick_at(1.0 + i, counter));
    }
    check(game.grade(0) == c.expected, "letra de calificación");
  }
}

void test_finishes_after_ending() {
  // Row 4 is the last; the song settles five rows later and the ending lasts 240 frames.
  piu::Game game = make_game(chart_with_rows({{1.0, 1}}));
  std::int64_t tick = 0;
  run_until(game, tick, 240 * 2);
  check(!game.finished(), "no termina antes de tiempo");
  check(game.stats(0).state == piu::LifeState::kPlaying, "sigue jugando");
  run_until(game, tick, 240 * 3);
  check(game.stats(0).state == piu::LifeState::kBelowLine || game.stats(0).state == piu::LifeState::kCleared, "decide al terminar");
  run_until(game, tick, 240 * 11);
  check(game.finished(), "la animación final termina");
}

void test_life_changes_and_clamps() {
  // 2nd, life level 0: Perfect +0.3, Miss -6.5.
  piu::Game game = make_game(chart_with_rows({{1.0, 1}, {2.0, 1}}));
  std::int64_t tick = 0;
  check(near(game.stats(0).life, 15.0, 1e-6), "empieza en 15");
  tap(game, tick, 0, tick_at(1.0, kPerfectAt));
  run_until(game, tick, tick_at(1.0, kPerfectAt) + 4);
  check(near(game.stats(0).life, 15.3, 1e-5), "Perfect suma 0.3 en el nivel 0");
  run_until(game, tick, tick_after(2.0) + 4);
  check(near(game.stats(0).life, 8.8, 1e-5), "Miss resta 6.5 en el nivel 0");
  check(game.stats(0).late_misses == 1, "cuenta el Miss");
}

void test_failure_after_long_danger() {
  piu::Chart chart;
  chart.row_seconds = 0.25;
  for (int i = 0; i < 800; ++i) {
    piu::ChartRow row;
    row.index = 4 + i;
    row.time = 1.0 + i * 0.25;
    row.mask = {1, 0};
    chart.rows.push_back(row);
  }
  piu::GameOptions options;
  options.stage = 2;
  piu::Game game(std::move(chart), piu::Bga{}, piu::Bga{}, arrow_assets(), options);
  std::int64_t tick = 0;
  run_until(game, tick, 240 * 130);
  check(game.stats(0).danger || game.stats(0).state == piu::LifeState::kFailed, "entra a peligro");
  check(game.stats(0).life <= -5.0f + 1e-4f, "no baja del mínimo");
  run_until(game, tick, 240 * 195);
  check(game.stats(0).state == piu::LifeState::kFailed, "falla tras 600 cuadros en peligro");
  check(game.finished(), "termina la animación de fallo");
}

piu::Chart long_chart() {
  piu::Chart chart;
  chart.row_seconds = 0.25;
  for (int i = 0; i < 800; ++i) {
    piu::ChartRow row;
    row.index = 4 + i;
    row.time = 1.0 + i * 0.25;
    row.mask = {1, 0};
    chart.rows.push_back(row);
  }
  return chart;
}

void test_failure_hides_the_song_bga() {
  piu::Assets assets = arrow_assets();
  assets.set_texture("bg", {9, 640, 480});
  piu::Bga bga;
  piu::BgaLayer layer;
  layer.name = "bg.tga";  // 2nd: whole-texture layers are named .tga.
  layer.keys.push_back({0, 0, 0, 0, 0, 1, 0, 1, 1, 1, 1, true});
  layer.keys.push_back({1000000, 0, 0, 0, 0, 1, 0, 1, 1, 1, 1, true});
  bga.layers.push_back(layer);
  piu::GameOptions options;
  options.stage = 2;
  piu::Game game(long_chart(), bga, piu::Bga{}, assets, options);
  const auto draws_bga = [&] {
    piu::DrawList list;
    game.draw(list, 0.0);
    return std::any_of(list.batches().begin(), list.batches().end(), [](const auto& b) { return b.texture == 9; });
  };
  std::int64_t tick = 0;
  run_until(game, tick, 240 * 5);
  check(draws_bga(), "el BGA se ve mientras se juega");
  while (game.stats(0).state != piu::LifeState::kFailed && tick < 240 * 195) run_until(game, tick, tick + 24);
  check(game.stats(0).state == piu::LifeState::kFailed, "llega a fallar");
  run_until(game, tick, tick + 240 * 2);
  check(!draws_bga(), "el BGA de la cancion se oculta en la animacion de fallo");
}

void test_scene_flight() {
  const auto scene = piu::parse_scene(R"({"models":[{"positions":[0,0,0, 1,0,0, 0,1,0],"uvs":[0,0, 1,0, 0,1],
      "parts":[{"material":"WAV02","faces":[[0,1,2,0,1,2]]}]}],"materials":{"wav02":"arrow04"},
      "camera":[[0,0,0,0,1,0],[1,0,0,1,1,0]]})");
  check(scene.has_value(), "escena válida");
  check(scene->models[0].parts[0].vertices.size() == 15 && scene->models[0].parts[0].texture == "arrow04", "convierte caras");
  check(piu::scene_base_model(0) == 0 && piu::scene_base_model(25) == 1 && piu::scene_base_model(498) == 17, "rangos");

  const auto matrix = piu::scene_matrix(scene->camera[0]);
  const double t = 1.0 / std::tan(40.0 * 3.14159265358979 / 180.0);
  check(near(matrix[0], t * 0.75, 1e-4) && near(matrix[9], t, 1e-4) && near(matrix[7], 1.0, 1e-5), "proyección con Z hacia arriba");
  check(near(matrix[6], 17.0 / 15.0, 1e-4), "dibuja hasta 16 unidades");

  piu::GameOptions options;
  options.flight = &*scene;
  piu::Game game(chart_with_rows({{1.0, 1}}), piu::Bga{}, piu::Bga{}, arrow_assets(), options);
  std::int64_t tick = 0;
  run_until(game, tick, 16);
  piu::DrawList list;
  game.draw(list, 0.0);
  check(list.scene() == &*scene, "usa el vuelo como fondo");

  int shared_counter = 3;
  piu::GameOptions next_song;
  next_song.flight = &*scene;
  next_song.flight_counter = &shared_counter;
  piu::Game carried(chart_with_rows({{1.0, 1}}), piu::Bga{}, piu::Bga{}, arrow_assets(), next_song);
  check(shared_counter == 3, "el vuelo sigue donde se quedo");
  std::int64_t carried_tick = 0;
  run_until(carried, carried_tick, 4);
  check(shared_counter != 3, "y avanza con la cancion");

  piu::GameOptions remix;
  remix.flight = &*scene;
  remix.stage = 2;
  piu::Game nonstop(long_chart(), piu::Bga{}, piu::Bga{}, arrow_assets(), remix);
  std::int64_t nonstop_tick = 0;
  run_until(nonstop, nonstop_tick, 240 * 130);
  // 2nd: REMIX (0x800) enters danger without looking at STAGE BREAK; the 1st never did.
  check(nonstop.stats(0).danger || nonstop.stats(0).state == piu::LifeState::kFailed, "REMIX entra a peligro");
}

void test_stage_one_cannot_fail() {
  piu::Chart chart;
  chart.row_seconds = 0.25;
  for (int i = 0; i < 800; ++i) {
    piu::ChartRow row;
    row.index = 4 + i;
    row.time = 1.0 + i * 0.25;
    row.mask = {1, 0};
    chart.rows.push_back(row);
  }
  piu::Game game(std::move(chart), piu::Bga{}, piu::Bga{}, arrow_assets(), options_none());
  std::int64_t tick = 0;
  run_until(game, tick, 240 * 195);
  check(game.stats(0).state == piu::LifeState::kPlaying && !game.stats(0).danger, "en la etapa 1 no se falla");
}

void test_frame_limiter_holds_60_fps() {
  const auto frames_in_a_second = [](double hz) {
    piu::FrameLimiter limiter;
    int drawn = 0;
    const int refreshes = static_cast<int>(hz) * 10;
    for (int i = 0; i < refreshes; ++i) drawn += limiter.due(i * 1000.0 / hz) ? 1 : 0;
    return drawn / 10.0;
  };
  check(near(frames_in_a_second(60.0), 60.0, 0.2), "a 60 Hz dibuja todos los cuadros");
  check(near(frames_in_a_second(120.0), 60.0, 0.2), "a 120 Hz se queda en 60");
  check(near(frames_in_a_second(144.0), 60.0, 0.2), "a 144 Hz se queda en 60");
  check(near(frames_in_a_second(240.0), 60.0, 0.2), "a 240 Hz se queda en 60");
}

void test_display_swap_interval() {
  check(piu::display_swap_interval(60) == 1 && piu::display_swap_interval(59) == 1, "a 60 Hz cada cuadro dura un refresco");
  check(piu::display_swap_interval(120) == 2 && piu::display_swap_interval(119) == 2, "a 120 Hz cada cuadro dura dos");
  check(piu::display_swap_interval(180) == 3 && piu::display_swap_interval(240) == 4, "los multiplos de 60 quedan parejos");
  check(piu::display_swap_interval(144) == 1 && piu::display_swap_interval(165) == 1, "otras frecuencias no se pueden repartir");
  // The display paces the game by itself only when its rate is a multiple of 60.
  check(piu::display_paces_60(60) && piu::display_paces_60(59) && piu::display_paces_60(120), "60 y 120 Hz marcan el paso");
  check(!piu::display_paces_60(144) && !piu::display_paces_60(75) && !piu::display_paces_60(0), "144 y 75 Hz usan el limitador");
  check(piu::display_swap_interval(75) == 1 && piu::display_swap_interval(100) == 1, "ni las intermedias");
  check(piu::display_swap_interval(0) == 1, "sin dato espera un refresco");
}

void test_calibration() {
  std::vector<double> taps(16, 37.0);
  piu::TapMeasure steady = piu::measure_taps(taps);
  check(steady.offset_ms == 37 && steady.steady, "toques iguales dan su promedio");

  // Around the seam of the beat: 595 and 5 are 10 ms apart, and their center is 0.
  taps.clear();
  for (int i = 0; i < 8; ++i) {
    taps.push_back(595.0);
    taps.push_back(5.0);
  }
  steady = piu::measure_taps(taps);
  check(std::abs(steady.offset_ms) <= 1 && steady.steady, "promedia a traves del final del beat");

  taps.assign(16, 10.0);
  taps[0] = 280.0;
  taps[1] = 250.0;
  steady = piu::measure_taps(taps);
  check(near(steady.offset_ms, 10, 1) && steady.steady, "descarta los toques sueltos");

  taps.clear();
  for (int i = 0; i < 16; ++i) taps.push_back(i * 12.0);
  check(!piu::measure_taps(taps).steady, "toques irregulares no se aceptan");

  taps.assign(16, 590.0);
  check(piu::measure_taps(taps).offset_ms == -10, "tocar antes del beat da negativo");
  taps.assign(16, 299.0);
  check(piu::measure_taps(taps).offset_ms == 299, "mide retrasos grandes");

  const std::string wav = piu::make_click_track();
  check(wav.compare(0, 4, "RIFF") == 0 && wav.size() == 44 + 40 * 26460 * 2, "pista del beat");
  const auto sample = [&](std::size_t frame) {
    return static_cast<std::int16_t>(static_cast<unsigned char>(wav[44 + frame * 2]) |
                                     static_cast<unsigned char>(wav[45 + frame * 2]) << 8);
  };
  check(std::abs(sample(6)) > 3000 && std::abs(sample(26460 + 6)) > 3000, "un golpe en cada beat");
  check(sample(13000) == 0, "silencio entre golpes");

  const piu::Texture none;
  piu::CalibrationScreen screen(25, false, none);
  check(screen.wants_audio(), "el beat suena al abrir");
  screen.tap(-5.0);
  for (int i = 0; i < 4; ++i) screen.tap(i * piu::kCalibrationBeatMs + 200.0);
  for (int i = 4; i < 19; ++i) screen.tap(i * piu::kCalibrationBeatMs + 40.0);
  check(screen.wants_audio(), "falta un toque");
  screen.click(500.0f, 440.0f);
  check(screen.result() == piu::CalibrationScreen::Result::kRunning, "no se guarda antes de terminar");
  screen.tap(19 * piu::kCalibrationBeatMs + 40.0);
  check(!screen.wants_audio(), "el beat para al terminar");
  check(screen.offset_ms() == 25, "aun no cambia lo guardado");
  screen.click(500.0f, 440.0f);
  check(screen.result() == piu::CalibrationScreen::Result::kSaved && screen.offset_ms() == 40, "guarda sin el calentamiento");

  piu::CalibrationScreen again(25, false, none);
  for (int i = 0; i < 20; ++i) again.tap(i * piu::kCalibrationBeatMs + i * 12.0);
  again.click(500.0f, 440.0f);
  check(again.result() == piu::CalibrationScreen::Result::kRunning, "irregular no se puede guardar");
  again.click(320.0f, 440.0f);
  check(again.wants_audio(), "repetir vuelve a sonar");
  again.click(100.0f, 440.0f);
  check(again.result() == piu::CalibrationScreen::Result::kSaved && again.offset_ms() == 0, "poner en cero");

  piu::CalibrationScreen left(25, false, none);
  left.cancel();
  check(left.result() == piu::CalibrationScreen::Result::kCancelled && left.offset_ms() == 25, "cancelar conserva");

  piu::FixedClock clock;
  clock.start(1000.0, 200.0);
  check(near(clock.song_ms_at(1100.0), 300.0, 1e-9), "posicion de la cancion");
}

void test_coins() {
  piu::CoinBox box;
  check(box.coins_per_credit() == 5 && box.text() == "0", "por defecto 5 monedas");
  box.add_credits(2);
  check(box.coins() == 10 && box.credits() == 2, "los creditos gratis valen monedas completas");
  box.reset();
  check(box.coins() == 0, "apagar la maquina borra los creditos");
  for (int i = 0; i < 7; ++i) box.insert();
  check(box.credits() == 1 && box.text() == "1(2/5)", "texto con monedas pendientes");
  check(box.can_start(1) && !box.can_start(2), "alcanza para un jugador");
  check(box.consume() && box.coins() == 2, "descuenta un crédito");
  check(!box.consume(), "sin crédito no descuenta");
  box.configure(1, false);
  check(box.text() == "2", "con una moneda por crédito no hay pendientes");
  // 2nd: 0 coins per credit is FREE PLAY: always a credit, nothing charged, and a
  // coin is not even counted.
  box.configure(0, false);
  check(box.free_play() && box.can_start(5) && box.can_afford_one() && box.has_coins() && box.consume() &&
            box.coins() == 2 && box.text() == "FREE PLAY",
        "FREE PLAY");
  box.insert();
  check(box.coins() == 2 && box.next_coin_sound() < 0, "en FREE PLAY la moneda no cuenta ni suena");
  // EVENT: starting needs a credit, but nothing is charged.
  box.configure(1, true);
  check(!box.free_play() && box.can_start(2) && !box.can_start(3) && box.consume() && box.coins() == 2,
        "EVENT no descuenta créditos");
  box.reset();
  check(!box.has_coins() && box.consume(), "EVENT deja entrar sin créditos");
}

void test_results_screen() {
  piu::Assets assets;
  assets.set_texture("dec2", {1, 256, 256});
  assets.set_texture("arrow01", {2, 256, 256});
  std::string sprites = "TYPE TILE\n";
  for (int i = 0; i < 0x73; ++i) sprites += "T arrow01.tga 10 10 20 20 0 0 20 20\n";
  assets.set_sprite("gamescr", sprites);

  std::array<piu::ResultPlayer, 2> players{};
  players[0].active = true;
  players[0].counts = {3, 2, 0, 0, 0, 3};
  players[0].points = 12345;
  players[0].grade = 'A';

  piu::ResultsScreen count(players, assets);
  for (int i = 0; i < 4; ++i) count.step();
  piu::DrawList first;
  count.draw(first);
  std::size_t base_quads = first.vertices().size() / 6;
  // 2nd: 8 background pieces, the title and two bars, then score and the first row.
  check(base_quads == 8 + 4 + 1 + 7 + 1 + 3, "fondo, score y primera fila");
  int frames = 0;
  while (!count.finished() && frames < 2000) {
    for (int i = 0; i < 4; ++i) count.step();
    ++frames;
  }
  check(count.finished(), "termina");
  check(frames > 180 + 30 + 6 * 21 - 10 && frames < 390, "conteo, medio segundo de pausa y 3 s con la letra");

  piu::ResultsScreen skipped(players, assets);
  for (int i = 0; i < 4; ++i) skipped.step();
  skipped.press_center(1);
  for (int i = 0; i < 8; ++i) skipped.step();
  piu::DrawList not_skipped;
  skipped.draw(not_skipped);
  check(not_skipped.vertices().size() == first.vertices().size(), "el centro de un jugador ausente no salta");
  skipped.press_center(0);
  for (int i = 0; i < 4; ++i) skipped.step();
  piu::DrawList hold;
  skipped.draw(hold);
  check(hold.vertices().size() == not_skipped.vertices().size(), "al saltar se queda la imagen del conteo");
  for (int i = 0; i < 4 * (30 + 2); ++i) skipped.step();
  piu::DrawList final_screen;
  skipped.draw(final_screen);
  check(final_screen.vertices().size() / 6 == 8 + 4 + 1 + 7 + 5 + 2 + 3 * 6 + 1, "la letra aparece al final");
  // The letter is one piece drawn in black at 0.4.
  const piu::Vertex& letter = final_screen.vertices().back();
  check(letter.color.r == 0.0f && near(letter.color.a, 0.4, 1e-6), "la letra va en negro al 40 %");

  // 44d94 reads the center as held: one still held when the screen opens skips the count.
  piu::ResultsScreen held(players, assets);
  held.set_center_held(0, true);
  for (int i = 0; i < 4 * (1 + 30 + 2); ++i) held.step();
  piu::DrawList held_final;
  held.draw(held_final);
  check(held_final.vertices().size() == final_screen.vertices().size(), "un centro sostenido salta el conteo");
}

void test_ending_clip_time() {
  // Same chart, cleared and failed: each ending uses its own part of gameview.bga.
  piu::Chart chart;
  chart.row_seconds = 0.25;
  for (int i = 0; i < 8; ++i) {
    piu::ChartRow row;
    row.index = 4 + i;
    row.time = 1.0 + i * 0.25;
    row.mask = {1, 0};
    chart.rows.push_back(row);
  }
  piu::Chart missed = chart;
  piu::Game cleared = make_game(std::move(chart));
  std::int64_t tick = 0;
  for (int i = 0; i < 8; ++i) tap(cleared, tick, 0, tick_at(1.0 + i * 0.25, kPerfectAt));
  run_until(cleared, tick, 240 * 12);
  check(cleared.stats(0).state == piu::LifeState::kCleared && cleared.finished(), "pasa con vida");
  check(cleared.ending_time() == 0x78, "al pasar la animación se detiene en 0x78");

  piu::Game below = make_game(std::move(missed));
  tick = 0;
  // The last row is 11: the song settles at row 16, step 960.
  run_until(below, tick, 960 + 4 * 20);
  check(below.stats(0).state == piu::LifeState::kBelowLine, "falló por misses");
  check(below.ending_time() < 0x1f, "antes de 0x1f el clip va directo");
  run_until(below, tick, 960 + 4 * 60);
  check(below.ending_time() > 0x70, "después salta a la parte de stage failed");
}

void test_stage_break() {
  const auto make = [](int stage, int stage_break) {
    piu::Chart chart;
    chart.row_seconds = 0.25;
    for (int i = 0; i < 800; ++i) {
      piu::ChartRow row;
      row.index = i;
      row.time = 1.0 + i * 0.25;
      row.mask = {1, 0};
      chart.rows.push_back(row);
    }
    piu::GameOptions options;
    options.stage = stage;
    options.stage_break = stage_break;
    return piu::Game(std::move(chart), piu::Bga{}, piu::Bga{}, arrow_assets(), options);
  };
  piu::Game one = make(1, 0);
  std::int64_t tick = 0;
  run_until(one, tick, 240 * 195);
  check(one.stats(0).danger, "con 1 STAGE ya se puede fallar la etapa 1");
  piu::Game three = make(2, 2);
  tick = 0;
  run_until(three, tick, 240 * 195);
  check(!three.stats(0).danger, "con 3 STAGE la etapa 2 no se falla");
}

void test_modifiers() {
  const auto chart_with = [](std::uint16_t p1, std::uint16_t p2) {
    piu::Chart chart;
    chart.row_seconds = 0.25;
    piu::ChartRow row;
    row.index = 4;
    row.time = 1.0;
    row.mask = {p1, p2};
    chart.rows.push_back(row);
    return chart;
  };
  // Mirror swaps down-left with up-right, as the original does.
  piu::GameOptions mirror;
  mirror.option_words = {piu::option_bits::kMirror, 0};
  piu::Game mirrored(chart_with(1u, 0), piu::Bga{}, piu::Bga{}, arrow_assets(), mirror);
  std::int64_t tick = 0;
  const std::int64_t at = tick_at(1.0, kPerfectAt);
  mirrored.queue_input({at, 3, true});
  run_until(mirrored, tick, at + 8);
  check(mirrored.stats(0).last == piu::Judgment::kPerfect, "mirror mueve la flecha 0 a la columna 3");

  // Speed is per player: X2 reaches the zone at another moment.
  piu::GameOptions fast;
  fast.option_words = {0x10, 0};
  piu::Game speedy(chart_with(1u, 1u), piu::Bga{}, piu::Bga{}, arrow_assets(), fast);
  tick = 0;
  const std::int64_t early = at - 4 * 2;
  speedy.queue_input({early, 5, true});
  run_until(speedy, tick, early + 8);
  check(speedy.stats(1).last != piu::Judgment::kPerfect || speedy.stats(0).last == piu::Judgment::kNone,
        "la velocidad cambia por jugador");

  // Mirror alone is the only special option that mirrors.
  piu::GameOptions both;
  both.option_words = {piu::option_bits::kMirror | piu::option_bits::kVanish, 0};
  piu::Game plain(chart_with(1u, 0), piu::Bga{}, piu::Bga{}, arrow_assets(), both);
  tick = 0;
  plain.queue_input({at, 0, true});
  run_until(plain, tick, at + 8);
  check(plain.stats(0).last == piu::Judgment::kPerfect, "con otro truco ya no hace mirror, como el original");

  // Copy sends player one's arrows to player two.
  piu::GameOptions copy;
  copy.option_words = {piu::option_bits::kCopy, 3u};  // Both players in.
  piu::Game copied(chart_with(2u, 16u), piu::Bga{}, piu::Bga{}, arrow_assets(), copy);
  tick = 0;
  copied.queue_input({at, 5 + 1, true});
  run_until(copied, tick, at + 8);
  check(copied.stats(1).last == piu::Judgment::kPerfect, "J2 copia a J1");

  // The real case: two players with a copy play the _1 chart, which only has player 1's
  // steps. The original copies them to player 2 before it counts each side's rows
  // (38534: 3feb4 / 3ff04 with both players in +0x12f), so player 2 plays too.
  for (const std::uint32_t trick : {piu::option_bits::kCopy, piu::option_bits::kCopyReversed}) {
    piu::GameOptions couple;
    couple.option_words = {trick, 3u};
    piu::Game game(chart_with(1u, 0), piu::Bga{}, piu::Bga{}, arrow_assets(), couple);
    tick = 0;
    const int panel = trick == piu::option_bits::kCopy ? 5 + 0 : 5 + 4;
    game.queue_input({at, panel, true});
    run_until(game, tick, at + 8);
    check(game.stats(1).state != piu::LifeState::kAbsent, "con copia y dos jugadores el J2 juega");
    check(game.stats(1).last == piu::Judgment::kPerfect, "el J2 pisa los pasos copiados del _1");
  }
  // A single player with a copy code plays alone.
  {
    piu::GameOptions single;
    single.option_words = {piu::option_bits::kCopy, 1u};
    piu::Game game(chart_with(1u, 0), piu::Bga{}, piu::Bga{}, arrow_assets(), single);
    check(game.stats(1).state == piu::LifeState::kAbsent, "con un jugador la copia no hace nada");
  }
}

void test_please_wait_and_icons() {
  piu::Assets assets = arrow_assets();
  std::string sprites = "TYPE TILE\n";
  for (int i = 0; i < 0x90; ++i) sprites += "T arrow01.tga 10 10 20 20 0 0 20 20\n";
  assets.set_sprite("gamescr", sprites);
  const auto vertices_with = [&](piu::CoinBox& box, std::uint16_t p1, std::uint16_t p2, std::uint32_t word = 0) {
    piu::Chart chart;
    chart.row_seconds = 0.25;
    piu::ChartRow row;
    row.index = 0;
    row.time = 100.0;
    row.mask = {p1, p2};
    chart.rows.push_back(row);
    piu::GameOptions options;
    options.coins = &box;
    options.option_words = {word, 0};
    piu::Game game(std::move(chart), piu::Bga{}, piu::Bga{}, assets, options);
    std::int64_t tick = 0;
    // Frame 20 of the 60-frame cycle: pulse visible and the blink is on.
    run_until(game, tick, 4 * 20);
    piu::DrawList list;
    game.draw(list, 0.0);
    return list.vertices().size();
  };
  piu::CoinBox credit;
  for (int i = 0; i < 5; ++i) credit.insert();
  piu::CoinBox none;
  const std::size_t one_with_credit = vertices_with(credit, 1, 0);
  const std::size_t both_with_credit = vertices_with(credit, 1, 1);
  const std::size_t one_without = vertices_with(none, 1, 0);
  check(vertices_with(credit, 1, 0, 0x30 | piu::option_bits::kMirror) == one_with_credit + 2 * 6, "un ícono por modificador");
  check(one_with_credit > 0 && one_without > 0, "se pinta");
  check(both_with_credit > one_with_credit, "con dos jugadores no hay leyenda pero sí su hud");
}

void test_demo_autoplay() {
  piu::Chart chart;
  chart.row_seconds = 0.25;
  for (int i = 0; i < 200; ++i) {
    piu::ChartRow row;
    row.index = 4 + i;
    row.time = 1.0 + i * 0.25;
    row.mask = {1, 1};
    chart.rows.push_back(row);
  }
  piu::CoinBox box;
  piu::GameOptions options;
  options.demo = true;
  options.coins = &box;
  piu::Game game(std::move(chart), piu::Bga{}, piu::Bga{}, arrow_assets(), options);
  std::int64_t tick = 0;
  game.queue_input({100, 0, true});
  run_until(game, tick, 240 * 50);
  check(!game.finished(), "el demo sigue a los 50 segundos");
  for (int lane = 0; lane < 2; ++lane) {
    const piu::PlayerStats& stats = game.stats(lane);
    const int rows = stats.tally[0] + stats.tally[2];
    check(rows >= 195 && rows <= 198, "acierta todas las filas que ya pasaron");
    check(stats.tally[1] == 0 && stats.tally[3] == 0 && stats.tally[4] == 0, "nunca Great, Bad ni Miss");
    check(stats.tally[0] > rows / 2 && stats.tally[2] > rows / 6, "mezcla de Perfect y Good");
    check(stats.state == piu::LifeState::kPlaying, "no decide final");
  }
  run_until(game, tick, 240 * 51 + 1);
  check(game.finished(), "termina a los 51 segundos");

  piu::Chart short_chart;
  short_chart.row_seconds = 0.25;
  piu::ChartRow row;
  row.index = 4;
  row.time = 1.0;
  row.mask = {1, 0};
  short_chart.rows.push_back(row);
  piu::GameOptions coin_options;
  coin_options.demo = true;
  coin_options.coins = &box;
  piu::Game with_coin(std::move(short_chart), piu::Bga{}, piu::Bga{}, arrow_assets(), coin_options);
  tick = 0;
  run_until(with_coin, tick, 240);
  check(!with_coin.finished(), "sigue sin moneda");
  box.insert();
  check(with_coin.finished(), "una moneda termina el demo");
}

void test_attract_loop() {
  piu::Assets assets;
  assets.set_texture("intro", {1, 2560, 2280});
  assets.set_texture("white", {2, 4, 4});
  piu::Bga empty;
  piu::CoinBox box;
  piu::MachineSettings settings;
  check(settings.demo_sound == 0, "2nd: DEMO SOUND empieza apagado");
  {
    // Without DEMO SOUND the intro plays in silence (it checks DEMO SOUND first).
    piu::AttractLoop quiet(empty, empty, assets, box, settings);
    for (int i = 0; i < 430 * 4; ++i) quiet.step();
    check(quiet.phase() == piu::AttractLoop::Phase::kIntro && !quiet.take_event(), "intro sin musica con DEMO SOUND apagado");
  }
  settings.demo_sound = 1;
  piu::AttractLoop loop(empty, empty, assets, box, settings);
  const auto frames = [&](int count) {
    for (int i = 0; i < count * 4; ++i) loop.step();
  };
  using Phase = piu::AttractLoop::Phase;
  using Event = piu::AttractLoop::Event;
  frames(424);
  check(loop.phase() == Phase::kAndamiro, "Andamiro sigue en el cuadro 424");
  frames(2);
  check(loop.phase() == Phase::kIntro, "después va el intro");
  check(loop.take_event() == Event::kIntroMusicStart, "suena la pista del intro");
  frames(600);
  check(loop.phase() == Phase::kIntro, "el intro son 304 imágenes a 30 por segundo");
  frames(10);
  check(loop.phase() == Phase::kTitle, "después la pantalla de inicio");
  check(loop.take_event() == Event::kIntroMusicStop, "se detiene la música");
  frames(488);
  check(loop.phase() == Phase::kTitle, "sigue la pantalla de inicio");
  frames(28);
  check(loop.phase() == Phase::kDemo, "sin monedas pasa al demo");
  check(loop.take_event() == Event::kStartDemo && loop.demo_index() == 0, "pide el primer demo");
  loop.demo_finished();
  check(loop.phase() == Phase::kAndamiro, "vuelve a Andamiro");

  // A coin skips the intro and keeps the title on screen.
  box.configure(1, false);
  box.insert();
  box.insert();
  frames(2);
  check(loop.phase() == Phase::kTitle, "con moneda salta al inicio");
  frames(2000);
  check(loop.phase() == Phase::kTitle, "con monedas no se acaba el tiempo");
  loop.press_center(0);
  frames(1);
  check(box.coins() == 1, "cobra al entrar");
  frames(100);
  check(loop.phase() == Phase::kTitle, "espera al segundo jugador");
  frames(30);
  check(loop.take_event() == Event::kPlayersReady && loop.players() == 1, "empieza con un jugador");
}

void test_stage_cfg() {
  const char* text =
      "OFFSET 5 28\nTRACK 0 none none\nTRACK 3 eternal.bga t_love.spr\nMODE_NAME EASY\n"
      "SONG_NUM 2\nSONG 1 3 a_1.stf a_2.stf\nSONG 2 3 b_1.stf b_2.stf // comment\nSONG_NUM 1\nSONG 3 3 c_1.stf c_2.stf\n";
  const auto config = piu::parse_stage_cfg(text);
  check(config && config->cd_offset == 5 && config->cd_preview_offset == 28 && config->tracks.size() == 4, "lee las pistas");
  check(config && config->modes.size() == 1 && config->modes[0].stages.size() == 2 &&
            config->modes[0].stages[0][1].p2_step == "b_2.stf" && config->tracks[3].title == "t_love.spr",
        "lee modos, etapas y canciones");
}

void test_sound_test_goes_silent_on_exit() {
  piu::Assets assets;
  assets.set_texture("hfont1", {1, 256, 256});
  assets.set_texture("white", {2, 4, 4});
  piu::ServiceMenu menu(piu::MachineSettings{}, assets);
  for (int i = 0; i < 5; ++i) menu.press_test();  // SOUND TEST
  menu.press_service();
  menu.press_service();  // CD
  check(menu.take_track_request() == 1, "suena el CD");
  menu.press_test();
  menu.press_service();  // EFFECT
  menu.press_test();
  menu.press_service();  // EXIT
  check(menu.take_track_request() == 0, "al salir se detiene el CD");
  int last = -1;
  while (auto call = menu.sounds().take()) last = call->sound;
  check(last == piu::sfx::kStop, "al salir se detiene el efecto");
}

void test_key_map() {
  piu::KeyMap keys;
  check(keys.code(2) == "KeyS" && keys.action_for("Digit5") == piu::kKeyCoin1 && keys.action_for("KeyA") == -1, "teclas por defecto");
  check(piu::KeyMap::parse(keys.serialize()).has_value(), "lee lo que guarda");
  check(!piu::KeyMap::parse("KeyQ,KeyQ,KeyS,KeyE,KeyC,KeyM,KeyU,KeyK,KeyO,Period,Digit5,Digit6,F2,F3,F4").has_value(), "rechaza teclas repetidas");
  check(!piu::KeyMap::parse("").has_value() && !piu::KeyMap::parse("KeyQ").has_value(), "rechaza un guardado danado");
  check(piu::key_label("KeyQ") == "Q" && piu::key_label("Numpad7") == "N7" && piu::key_label("F12") == "F12" && piu::key_label("Period") == ".", "nombres de teclas");
  check(piu::key_label("Escape").empty() && piu::key_label("MetaLeft").empty(), "teclas reservadas");

  const piu::Texture atlas{1, 384, 192};
  piu::KeyMapScreen screen(keys, true, atlas);
  screen.press_key("KeyA");
  check(screen.keys().action_for("KeyA") == -1, "sin seleccion una tecla no hace nada");
  screen.click(166.0f, 186.0f);  // The center of the left pad.
  check(screen.selected() == 2, "clic en el centro del tapete");
  screen.press_key("KeyC");
  check(screen.selected() == 2 && screen.keys().code(2) == "KeyS", "una tecla en uso se rechaza");
  screen.press_key("KeyA");
  check(screen.selected() == -1 && screen.keys().code(2) == "KeyA", "asigna la tecla");
  screen.click(166.0f, 186.0f);
  screen.press_key("Escape");
  check(screen.selected() == -1 && screen.result() == piu::KeyMapScreen::Result::kRunning, "Esc cancela la captura");
  screen.click(100.0f, 440.0f);
  check(screen.keys().code(2) == "KeyS", "restablecer");
  screen.click(500.0f, 440.0f);
  check(screen.result() == piu::KeyMapScreen::Result::kSaved, "guardar");
  piu::KeyMapScreen other(keys, false, atlas);
  other.press_key("Escape");
  check(other.result() == piu::KeyMapScreen::Result::kCancelled, "Esc sale sin guardar");
  const piu::UiAtlas pixels = piu::make_ui_atlas();
  check(pixels.rgba.size() == static_cast<std::size_t>(pixels.width) * pixels.height * 4, "atlas completo");
  check(piu::ui::text_width("Map controls", 14.0f) > 40.0f, "el texto tiene ancho");
  check(piu::ui::text_width("Map controls", 22.0f) > piu::ui::text_width("Map controls", 14.0f), "crece con el tamano");
  check(piu::ui::text_width("Gu\xC3\xAD" "ate", 14.0f) > piu::ui::text_width("Guate", 14.0f), "letras con acento");
}

void test_second_player_turns_double_into_battle() {
  piu::StageConfig config;
  piu::StageMode mode;
  mode.stages = {{{1, 1, "a_1.stf", "a_2.stf"}}};
  config.tracks.resize(2);
  config.modes = {mode, mode, mode, mode, mode, mode};
  piu::Assets assets;
  assets.set_texture("bg", {9, 640, 480});
  piu::Bga screens;
  // 2nd: with no corner yet, md_sel1 holds frame 0 for one player and frame
  // 1200 (the two-player clip, Battle in the Double corner) for two.
  piu::BgaLayer battle;
  battle.index = 3;
  battle.name = "bg.tga";  // 2nd: whole-texture layers are named .tga.
  battle.keys.push_back({1190, 0, 0, 0, 0, 1, 0, 1, 1, 1, 1, true});
  battle.keys.push_back({1300, 0, 0, 0, 0, 1, 0, 1, 1, 1, 1, true});
  screens.layers.push_back(battle);
  piu::Bga empty;
  const auto make_session = [] {
    piu::SelectSession session;
    session.players = 1;
    session.stage = 1;
    return session;
  };
  piu::CoinBox box;
  box.configure(1, false);
  for (int i = 0; i < 2; ++i) box.insert();
  piu::SelectSession session = make_session();
  piu::SelectScreen screen(config, screens, empty, empty, assets, box, session, false);
  const auto advance = [&](piu::SelectScreen& s, int loops) {
    for (int i = 0; i < loops * 8; ++i) s.step();
  };
  const auto shows_battle = [&] {
    piu::DrawList list;
    screen.draw(list);
    return std::count_if(list.batches().begin(), list.batches().end(), [](const auto& b) { return b.texture == 9; }) > 0;
  };
  advance(screen, 2);
  check(!shows_battle(), "con un jugador la esquina es Double");
  screen.press(7);  // Center of the right pad.
  advance(screen, 2);
  check(session.players == 3 && shows_battle(), "al entrar el segundo jugador la esquina es Battle");

  piu::CoinBox other;
  other.configure(1, false);
  other.insert();
  piu::SelectSession blocked = make_session();
  piu::SelectScreen waiting(config, screens, empty, empty, assets, other, blocked, false);
  advance(waiting, 2);
  waiting.press(0);  // Down left: Double.
  advance(waiting, 2);
  waiting.press(7);
  advance(waiting, 2);
  check(blocked.players == 1, "con Double elegido no entra el segundo jugador");
}

void test_event_mode_selection() {
  // 2nd: EVENT (7) skips the mode screen and starts on its two-CD list.
  piu::StageConfig config;
  config.tracks.resize(4);
  piu::StageMode mode;
  mode.stages = {{{1, 1, "a_1.stf", "a_2.stf"}}};
  config.modes = {mode, mode, mode, mode, mode};
  piu::Assets assets;
  piu::Bga empty;
  piu::CoinBox box;
  box.configure(1, true);
  piu::SelectSession session;
  session.players = 3;
  session.stage = 1;
  piu::SelectScreen screen(config, empty, empty, empty, assets, box, session, true);
  check(session.mode == piu::kModeEvent && screen.take_event() == piu::SelectScreen::Event::kStopMusic, "EVENT va directo a la musica");
  check(session.option_words[0] == 0x1000, "EVENT con dos jugadores da 0x1000 al jugador 1");
}

void test_select_screen() {
  // 2nd mode screen.
  piu::StageConfig config;
  config.cd_offset = 5;
  config.cd_preview_offset = 33;
  config.tracks.resize(4);
  piu::StageMode single;
  single.name = "SINGLE";
  single.stages = {{{1, 3, "a_1.stf", "a_2.stf"}}};
  config.modes = {single, single, single, single, single};
  piu::Assets assets;
  piu::Bga empty;
  piu::CoinBox box;
  box.configure(1, false);
  piu::SelectSession session;
  session.players = 1;
  session.stage = 1;
  piu::SelectScreen screen(config, empty, empty, empty, assets, box, session, false);
  using Event = piu::SelectScreen::Event;
  const auto frames = [&](int count) {
    for (int i = 0; i < count * 4; ++i) screen.step();
  };
  check(screen.take_event() == Event::kPlayModeMusic && screen.track() == 4, "pista 4 en la pantalla de modo");
  frames(2);
  screen.press(3);  // Up right: the second SINGLE.
  frames(1);
  check(session.mode == 0, "todavía no confirma");
  screen.press(3);  // The same corner again confirms.
  frames(1);
  check(session.mode == piu::kModeHard, "pisar dos veces la misma esquina confirma");
  // Two steps per frame while the chosen corner leaves, until 0x91.
  frames(71);
  check(!screen.take_event().has_value(), "la salida dura 0x91 pasos");
  frames(2);
  check(screen.take_event() == Event::kStopMusic, "después sigue la música, que empieza callada");

  // With no corner, the 20 seconds run out and SINGLE (0) is chosen.
  piu::SelectSession idle;
  idle.players = 1;
  idle.stage = 1;
  idle.mode = 3;
  piu::SelectScreen waiting(config, empty, empty, empty, assets, box, idle, false);
  // seconds = (start + 1200 - now) / 60: below 1 with less than 60 frames left.
  for (int i = 0; i < 4 * 1130; ++i) waiting.step();
  check(idle.mode == 3, "con un segundo en el reloj sigue esperando");
  for (int i = 0; i < 4 * 60; ++i) waiting.step();
  check(idle.mode == 0, "al acabarse el tiempo queda SINGLE");
}

void test_io_panels_match_their_boxes() {
  piu::Assets assets;
  assets.set_texture("white", {2, 4, 4});
  // Engine panel, then the corner of its box on the left pad of the screen.
  const std::array<std::array<float, 3>, 5> panels = {{{0, 0x28, 0x140}, {1, 0x28, 0xa0}, {2, 0x78, 0xf0}, {3, 0xc8, 0xa0}, {4, 0xc8, 0x140}}};
  for (const auto& p : panels) {
    piu::ServiceMenu menu(piu::MachineSettings{}, assets);
    menu.press_service();  // I/O TEST
    menu.set_panel(static_cast<int>(p[0]), true);
    piu::DrawList list;
    menu.draw(list);
    bool lit_inside = false;
    bool lit_outside = false;
    for (const piu::Vertex& v : list.vertices()) {
      if (v.color.b != 0.0f || v.color.r != 1.0f || v.color.g != 1.0f) continue;
      const bool inside = v.x >= p[1] && v.x <= p[1] + 0x50 && v.y >= p[2] && v.y <= p[2] + 0x50;
      lit_inside = lit_inside || inside;
      lit_outside = lit_outside || !inside;
    }
    check(lit_inside && !lit_outside, "cada flecha prende su propio panel");
  }
}

void test_service_menu_rows_and_colors() {
  piu::Assets assets;
  assets.set_texture("hfont1", {1, 256, 256});
  assets.set_texture("white", {2, 4, 4});

  // 2nd GAME OPTION: 12 rows (DEBUG left out); CLEAR CONDITION zeroes the
  // two counters.
  piu::MachineSettings counted;
  counted.clear_counters = {3, 4};
  piu::ServiceMenu game(counted, assets);
  for (int i = 0; i < 3; ++i) game.press_test();  // GAME OPTION
  game.press_service();
  piu::DrawList rows;
  game.draw(rows);
  float last_y = 0.0f;
  for (const piu::Vertex& v : rows.vertices()) {
    if (v.x < 200.0f) last_y = std::max(last_y, v.y);
  }
  // The labels run from y = 110 every 20: EXIT is the 12th, at 330 (its glyphs reach 346).
  check(near(last_y, 346.0, 1e-3), "GAME OPTION tiene 12 filas desde y = 110, sin DEBUG");
  game.press_service();  // GAME MODE -> EVENT
  for (int i = 0; i < 9; ++i) game.press_test();  // CLEAR CONDITION
  game.press_service();
  check(game.settings().clear_counters == (std::array<int, 2>{3, 4}), "CLEAR CONDITION no guarda solo");
  game.press_test();  // SAVE AND EXIT
  game.press_service();
  check(game.settings().game_mode == 1 && game.settings().clear_counters == (std::array<int, 2>{0, 0}),
        "SAVE AND EXIT guarda el modo y los contadores en cero");

  piu::ServiceMenu eeprom(piu::MachineSettings{}, assets);
  eeprom.press_test();  // EEPROM TEST
  eeprom.press_service();
  piu::DrawList list;
  eeprom.draw(list);
  std::size_t yellow = 0;
  for (const piu::Vertex& v : list.vertices()) {
    if (v.color.r == 1.0f && v.color.g == 1.0f && v.color.b == 0.0f) ++yellow;
  }
  check(yellow == (36 + 36 + 7) * 6, "los valores de EEPROM TEST son amarillos");
}

void test_service_menu() {
  piu::Assets assets;
  assets.set_texture("hfont1", {1, 256, 256});
  assets.set_texture("white", {2, 4, 4});
  piu::MachineSettings start;
  start.difficulty = 0;
  piu::ServiceMenu menu(start, assets);
  for (int i = 0; i < 3; ++i) menu.press_test();  // GAME OPTION
  menu.press_service();
  menu.press_service();  // GAME MODE -> EVENT
  for (int i = 0; i < 4; ++i) menu.press_test();
  menu.press_service();  // DIFFICULTY -> NORMAL
  for (int i = 0; i < 7; ++i) menu.press_test();  // EXIT
  menu.press_service();
  check(menu.settings().game_mode == 0 && menu.settings().difficulty == 0, "EXIT no guarda");

  menu.press_service();  // Back in GAME OPTION with the cursor on EXIT.
  for (int i = 0; i < 5; ++i) menu.press_test();
  menu.press_service();  // Cursor wrapped to row 4: DIFFICULTY.
  for (int i = 0; i < 6; ++i) menu.press_test();  // SAVE AND EXIT
  menu.press_service();
  check(menu.settings().difficulty == 1, "SAVE AND EXIT guarda");

  menu.press_test();  // COIN OPTION
  menu.press_service();
  menu.press_service();  // 5 -> 6
  menu.press_test();
  menu.press_test();  // SAVE AND EXIT
  menu.press_service();
  check(menu.settings().coins_per_credit == 6, "monedas por crédito");

  // After 10 comes 0, FREE PLAY, then 1.
  piu::MachineSettings wrap;
  wrap.coins_per_credit = 10;
  piu::ServiceMenu coin(wrap, assets);
  for (int i = 0; i < 4; ++i) coin.press_test();
  coin.press_service();
  piu::DrawList ten;
  coin.draw(ten);
  coin.press_service();  // 10 -> FREE PLAY
  piu::DrawList free_play;
  coin.draw(free_play);
  // "1 CREDIT / 10 COINS" has 19 letters, "FREE PLAY" 9.
  check(ten.vertices().size() - free_play.vertices().size() == (19 - 9) * 6, "después de 10 viene FREE PLAY");
  coin.press_test();
  coin.press_test();
  coin.press_service();
  check(coin.settings().coins_per_credit == 0, "FREE PLAY se guarda como 0");
  coin.press_service();  // back in COIN OPTION, cursor on SAVE AND EXIT
  coin.press_test();
  coin.press_test();  // COIN SETTING
  coin.press_service();  // 0 -> 1
  coin.press_test();
  coin.press_test();
  coin.press_service();
  check(coin.settings().coins_per_credit == 1, "de FREE PLAY pasa a 1");

  for (int i = 0; i < 2; ++i) menu.press_test();  // EXIT
  piu::DrawList list;
  menu.draw(list);
  check(!list.vertices().empty(), "pinta el menú");
  menu.press_service();
  check(menu.exited(), "EXIT sale del menú");

  // The rows of the 2nd: STAGE NUMBER 3-5 pulls STAGE BREAK down; BATTLE 1-3; LANGUAGE,
  // DEBUG; DEFAULT SETTING leaves the coins and the counters.
  piu::MachineSettings rows;
  rows.stage_break = 3;  // 4 STAGE
  rows.coins_per_credit = 3;
  rows.clear_counters = {7, 8};
  piu::ServiceMenu options(rows, assets);
  for (int i = 0; i < 3; ++i) options.press_test();
  options.press_service();
  options.press_test();  // STAGE NUMBER
  options.press_service();  // 4 -> 5
  options.press_service();  // 5 -> 3: STAGE BREAK 4 -> 3
  options.press_test();  // BATTLE STAGE NUMBER
  options.press_service();  // 2 -> 3
  options.press_service();  // 3 -> 1
  options.press_test();  // LANGUAGE
  options.press_service();  // KOREA -> ENGLISH
  options.press_test();
  options.press_test();  // STAGE BREAK
  options.press_service();  // 3 -> 1 (past STAGE NUMBER)
  for (int i = 0; i < 5; ++i) options.press_test();  // SAVE AND EXIT (no DEBUG row)
  options.press_service();
  const piu::MachineSettings& saved = options.settings();
  check(saved.stage_number == 3 && saved.battle_stages == 1 && saved.language == 1 && saved.stage_break == 0 &&
            saved.debug == 0,
        "las filas nuevas de GAME OPTION");
  options.press_service();  // GAME OPTION again, cursor on SAVE AND EXIT
  for (int i = 0; i < 10; ++i) options.press_test();  // DEFAULT SETTING
  options.press_service();
  for (int i = 0; i < 2; ++i) options.press_test();  // SAVE AND EXIT
  options.press_service();
  check(options.settings().stage_number == 4 && options.settings().stage_break == 1 && options.settings().debug == 0 &&
            options.settings().coins_per_credit == 3 && options.settings().clear_counters == (std::array<int, 2>{7, 8}),
        "DEFAULT SETTING deja las monedas y los contadores");

  piu::MachineSettings bad;
  bad.coins_per_credit = 11;
  check(!bad.valid(), "valores fuera de rango se rechazan");
  piu::MachineSettings free;
  free.coins_per_credit = 0;
  check(free.valid(), "FREE PLAY es un valor válido de la EEPROM");
}

void test_chart_margin_table() {
  check(piu::chart_margin("CAT_1.stf") == 2 && piu::chart_margin("nova_db.stf") == 0, "tabla de márgenes");
  check(piu::chart_margin("desconocido.stf") == 0, "por defecto");
}

}  // namespace

void test_life_bar_alternates_per_drawn_frame() {
  piu::Game game = make_game(chart_with_rows({{1.0, 1}}));
  std::int64_t tick = 0;
  run_until(game, tick, 40);
  std::array<std::size_t, 4> sizes{};
  for (std::size_t i = 0; i < sizes.size(); ++i) {
    piu::DrawList list;
    game.draw(list, 0.0);
    sizes[i] = list.vertices().size();
  }
  check(sizes[0] == sizes[1] + 6 && sizes[2] == sizes[0] && sizes[3] == sizes[1], "el relleno alterna sin avanzar el reloj");
}

void test_two_life_bars_blink_together() {
  piu::Chart chart = chart_with_rows({{1.0, 1}});
  chart.rows[0].mask[1] = 1;
  piu::Game game(std::move(chart), piu::Bga{}, piu::Bga{}, arrow_assets(), options_none());
  std::int64_t tick = 0;
  run_until(game, tick, 40);
  std::array<std::size_t, 4> sizes{};
  for (std::size_t i = 0; i < sizes.size(); ++i) {
    piu::DrawList list;
    game.draw(list, 0.0);
    sizes[i] = list.vertices().size();
  }
  // 2nd: each bar has its own toggle and both start at 0, so in a fresh game
  // they blink together.
  check(sizes[0] == sizes[1] + 12 && sizes[2] == sizes[0] && sizes[3] == sizes[1], "las dos barras parpadean juntas");
}

void test_demo_label_is_bright_with_the_left_bar() {
  piu::GameOptions options;
  options.demo = true;
  piu::Game game(chart_with_rows({{1.0, 1}}), piu::Bga{}, piu::Bga{}, arrow_assets(), options);
  std::int64_t tick = 0;
  run_until(game, tick, 40);
  piu::DrawList bright;
  game.draw(bright, 0.0);
  piu::DrawList dim;
  game.draw(dim, 0.0);
  check(!bright.vertices().empty() && near(bright.vertices().back().color.r, 1.0, 1e-6), "brillante en el cuadro de la barra izquierda");
  check(!dim.vertices().empty() && near(dim.vertices().back().color.a, 0.3, 1e-6), "tenue en el cuadro de la barra derecha");
}

piu::Game battle_game(piu::BattleBar* bar, int stage = 1, int stages = 2) {
  piu::GameOptions options;
  options.option_words = {0, 0x400 | 3};
  options.battle_bar = bar;
  options.stage = stage;
  options.battle_stage_count = stages;
  // A single chart: player 1's steps only.
  return piu::Game(chart_with_rows({{1.0, 1}, {2.0, 2}, {3.0, 4}}), piu::Bga{}, piu::Bga{}, arrow_assets(), options);
}

void test_battle_plays_player_one_steps_on_both_pads() {
  // 2nd: Battle copies player 1's steps to player 2; both are judged as usual.
  piu::BattleBar bar;
  piu::Game game = battle_game(&bar);
  check(game.uses_player(0) && game.uses_player(1), "los dos juegan");
  std::int64_t tick = 0;
  tap(game, tick, 5, tick_at(1.0, kPerfectAt));
  run_until(game, tick, tick_after(1.0));
  check(game.stats(1).tally[0] == 1 && game.stats(0).tally[4] == 1, "J2 pisa la fila de J1 y J1 la falla");
  // Perfect pulls 20 and Miss nothing, from 50 each.
  check(bar.pulls[0] == 50 && bar.pulls[1] == 70, "Perfect jala 20, Miss nada");
}

void test_battle_knot_follows_the_pulls() {
  piu::BattleBar bar;
  piu::Game game = battle_game(&bar);
  std::int64_t tick = 0;
  tap(game, tick, 0, tick_at(1.0, kPerfectAt));
  // The target is 1000 - 1000 x 70 / 120 = 416 (cut toward zero); the knot moves
  // one pixel per frame.
  const int before = bar.knot;
  run_until(game, tick, tick + 40);
  check(bar.pulls[0] == 70 && bar.knot == before - 10, "el nudo va a la izquierda un pixel por cuadro");
  run_until(game, tick, tick + 4 * 200);
  check(bar.knot == 416, "se detiene en 1000 - 1000 x J1 / (J1 + J2)");
  piu::DrawList list;
  game.draw(list, 0.0);
  bool red = false;
  for (const piu::Vertex& v : list.vertices()) red = red || (v.color.r == 1.0f && v.color.g == 0.0f && near(v.color.a, 0.6, 1e-6));
  check(red, "la barra roja se dibuja");
}

void test_battle_bar_carries_over_stages() {
  // Every song starts the pulls at 50; only stage 1 clears the totals and the knot.
  piu::BattleBar bar;
  bar.knot = 420;
  bar.totals = {300, 200};
  bar.pulls = {90, 10};
  {
    piu::Game second = battle_game(&bar, 2);
    check(bar.knot == 420 && bar.totals[0] == 300 && bar.pulls[0] == 50 && bar.pulls[1] == 50, "la etapa 2 sigue la barra");
  }
  {
    piu::Game first = battle_game(&bar, 1);
    check(bar.knot == 500 && bar.totals[0] == 0 && bar.totals[1] == 0, "la etapa 1 la reinicia");
  }
}

void test_battle_cannot_fail_and_ends_together() {
  piu::BattleBar bar;
  piu::Game game = battle_game(&bar);
  std::int64_t tick = 0;
  // Nobody steps: no danger, no failure; five rows after the last step both clear.
  run_until(game, tick, tick_after(3.0) + 6 * 60 + 8);
  check(game.stats(0).state == piu::LifeState::kCleared && game.stats(1).state == piu::LifeState::kCleared,
        "los dos terminan juntos");
  check(!game.stats(0).danger && !game.stats(1).danger, "Battle no tiene peligro");
  run_until(game, tick, tick + 62 * 4);
  check(game.finished(), "el cierre de Battle dura 60 cuadros");
}

void test_results_hold_keeps_the_last_counted_frame() {
  piu::Assets assets;
  assets.set_texture("dec2", {1, 256, 256});
  assets.set_texture("arrow01", {2, 256, 256});
  std::string sprites = "TYPE TILE\n";
  for (int i = 0; i < 0xdd; ++i) sprites += "T arrow01.tga 10 10 20 20 0 0 20 20\n";
  assets.set_sprite("gamescr", sprites);
  std::array<piu::ResultPlayer, 2> players{};
  players[0].active = true;
  players[0].counts = {50, 5, 1, 0, 0, 40};
  players[0].points = 1000;
  players[0].grade = 'A';
  piu::ResultsScreen screen(players, assets);
  const auto quads = [&] {
    piu::DrawList list;
    screen.draw(list);
    return list.vertices().size() / 6;
  };
  for (int i = 0; i < 4 * 10; ++i) screen.step();
  const std::size_t counting = quads();
  screen.press_center(0);
  for (int i = 0; i < 4 * 2; ++i) screen.step();
  check(quads() == counting, "al saltar no aparecen filas nuevas en cero");
  for (int i = 0; i < 4 * 70; ++i) screen.step();
  check(quads() > counting, "el final muestra todas las filas");
}

void test_battle_results_show_win_and_lose() {
  // 2nd: Battle shows no letters and plays no letter sound. Player 1 ahead:
  // 0x4d and 0x4e; behind: 0x4f and 0x4c; level: 0x4b alone. No scores are drawn.
  piu::Assets assets;
  assets.set_texture("dec2", {1, 256, 256});
  assets.set_texture("arrow01", {2, 256, 256});
  std::string sprites = "TYPE TILE\n";
  for (int i = 0; i < 0x73; ++i) sprites += "T arrow01.tga " + std::to_string(i) + " 10 20 20 0 0 20 20\n";
  assets.set_sprite("gamescr", sprites);
  std::array<piu::ResultPlayer, 2> players{};
  players[0].active = players[1].active = true;
  players[0].grade = players[1].grade = 'A';
  const auto final_frame = [&](bool battle, int p1, int p2, std::vector<int>& sounds) {
    players[0].points = p1;
    players[1].points = p2;
    piu::ResultsScreen screen(players, assets, true, battle);
    for (int i = 0; i < 240 * 12 && !screen.closing(); ++i) {
      screen.step();
      while (auto call = screen.sounds().take()) sounds.push_back(call->sound);
    }
    piu::DrawList list;
    screen.draw(list);
    std::vector<int> pieces;
    for (std::size_t q = 0; q < list.vertices().size(); q += 6) {
      if (list.vertices()[q].color.a < 0.5f) pieces.push_back(static_cast<int>(list.vertices()[q].x));
    }
    return std::make_pair(list.vertices().size() / 6, pieces);
  };
  std::vector<int> normal_sounds, battle_sounds, unused;
  const auto normal = final_frame(false, 10, 5, normal_sounds);
  const auto ahead = final_frame(true, 10, 5, battle_sounds);
  const auto behind = final_frame(true, 5, 10, unused);
  const auto level = final_frame(true, 7, 7, unused);
  check(ahead.second == (std::vector<int>{0x4d, 0x4e}), "J1 adelante: 0x4d y 0x4e");
  check(behind.second == (std::vector<int>{0x4f, 0x4c}), "J1 atrás: 0x4f y 0x4c");
  check(level.second == (std::vector<int>{0x4b}), "empate: solo 0x4b");
  check(normal.first == ahead.first + 2 * 8, "Battle no dibuja los puntos");
  check(std::find(normal_sounds.begin(), normal_sounds.end(), piu::sfx::kLetterA) != normal_sounds.end(), "la letra suena fuera de Battle");
  check(std::find(battle_sounds.begin(), battle_sounds.end(), piu::sfx::kLetterA) == battle_sounds.end(), "Battle no tiene sonidos de letra");
  piu::ResultsScreen skipped(players, assets, false, true, true);
  piu::DrawList nothing;
  skipped.draw(nothing);
  check(skipped.finished() && nothing.vertices().empty(), "antes de la última etapa no hay DANCE GRADE");
}

void test_results_stay_dark_after_closing() {
  piu::Assets assets;
  assets.set_texture("dec2", {1, 256, 256});
  assets.set_texture("arrow01", {2, 256, 256});
  std::string sprites = "TYPE TILE\n";
  for (int i = 0; i < 0xdd; ++i) sprites += "T arrow01.tga 10 10 20 20 0 0 20 20\n";
  assets.set_sprite("gamescr", sprites);
  std::array<piu::ResultPlayer, 2> players{};
  players[0].active = true;
  players[0].grade = 'A';
  piu::ResultsScreen screen(players, assets, true);
  for (int i = 0; i < 240 * 20 && !screen.finished(); ++i) screen.step();
  check(screen.finished(), "termina el cierre");
  piu::DrawList list;
  screen.draw(list);
  bool dark = !list.vertices().empty();
  for (const piu::Vertex& vertex : list.vertices()) dark = dark && vertex.color.r <= 0.0f;
  check(dark, "no vuelve a verse la pantalla al terminar el fundido");
}

void test_sprite_edges_stay_inside_their_tile() {
  piu::DrawList list;
  piu::emit_quad(list, {1, 256, 256}, 0.0f, 0.0f, 64.0f, 32.0f, 0.0f, 32.0f, 64.0f, 64.0f, piu::kIdentity,
                 {1.0f, 1.0f, 1.0f, 1.0f}, 0);
  const piu::Vertex& first = list.vertices()[0];
  check(near(first.u, 0.5 / 256.0, 1e-6) && near(first.v, 32.5 / 256.0, 1e-6), "el borde no toca la fila vecina");
}

void test_battle_needs_two_players() {
  piu::StageConfig config;
  config.tracks.resize(1);
  piu::StageMode mode;
  mode.stages = {{{1, 0, "a_1.stf", "a_2.stf"}}};
  config.modes = {mode, mode, mode, mode, mode, mode};
  piu::Assets assets;
  piu::Bga empty;
  piu::CoinBox box;
  box.configure(1, false);
  for (int players : {1, 3}) {
    piu::SelectSession session;
    session.players = players;
    session.stage = 1;
    piu::SelectScreen screen(config, empty, empty, empty, assets, box, session, false);
    for (int i = 0; i < 16; ++i) screen.step();
    screen.press(0);
    for (int i = 0; i < 16; ++i) screen.step();
    screen.press(0);
    for (int i = 0; i < 16; ++i) screen.step();
    check(session.mode == (players == 3 ? piu::kModeBattle : piu::kModeDouble), "abajo a la izquierda: Battle con dos jugadores");
  }
}

piu::StageConfig code_config() {
  piu::StageConfig config;
  config.tracks.resize(4);
  piu::StageMode mode;
  mode.stages = {{{1, 1, "a_1.stf", "a_2.stf"}, {1, 2, "b_1.stf", "b_2.stf"}, {1, 3, "c_1.stf", "c_2.stf"}, {1, 1, "d_1.stf", "d_2.stf"}}};
  mode.stages.push_back(mode.stages[0]);
  config.modes = {mode, mode, mode, mode, mode, mode};
  config.browse_count = 4;
  config.event_browse_count = 4;
  return config;
}

// Steps on panels one frame apart; digits: 1 down-left, 3 down-right, 5 center,
// 7 up-left, 9 up-right.
void enter_code(piu::SelectScreen& screen, const std::string& code, int base = 0) {
  for (char digit : code) {
    const int panel = digit == '1' ? 0 : digit == '3' ? 4 : digit == '5' ? 2 : digit == '7' ? 1 : 3;
    screen.press(base + panel);
    for (int i = 0; i < 4; ++i) screen.step();
    screen.release(base + panel);
  }
}

void test_codes_of_the_second() {
  // 2nd: the codes set options instead of toggling them (the 1st toggled).
  const piu::StageConfig config = code_config();
  piu::Assets assets;
  piu::Bga empty;
  piu::CoinBox box;
  box.configure(1, false);
  piu::SelectSession session;
  session.players = 1;
  session.stage = 2;  // Straight to the music screen.
  piu::SelectScreen screen(config, empty, empty, empty, assets, box, session, false);
  for (int i = 0; i < 4 * 12; ++i) screen.step();
  std::uint32_t& word = session.option_words[0];
  enter_code(screen, "55159357");
  enter_code(screen, "55159357");
  check((word & 0x200) != 0, "Mirror dos veces sigue puesto");
  enter_code(screen, "55153555");
  check((word & 0x70) == 0x40, "velocidad 0x40");
  enter_code(screen, "55755595");
  check((word & 0x70) == 0x10, "0x10 reemplaza a 0x40 (no se suman)");
  enter_code(screen, "55797955");
  enter_code(screen, "55979755");
  check((word & 0x3000) == 0x2000, "la copia al revés reemplaza a la copia");
  enter_code(screen, "79579579");
  check((word & 0x8000) != 0, "79579579 pone 0x8000");
  enter_code(screen, "13573159");
  check((word & 0x80) == 0, "13573159 no hace nada fuera de Double");
  enter_code(screen, "55555555");
  check(word == 0, "55555555 borra todo");
}

void test_secret_codes_change_the_mode() {
  const piu::StageConfig config = code_config();
  piu::Assets assets;
  piu::Bga empty;
  piu::CoinBox box;
  box.configure(1, false);
  {
    // 95197537 on the mode screen: the secret mode and its list of two CDs.
    piu::SelectSession session;
    session.players = 1;
    session.stage = 1;
    piu::SelectScreen screen(config, empty, empty, empty, assets, box, session, false);
    for (int i = 0; i < 8; ++i) screen.step();
    enter_code(screen, "95197537");
    check(session.mode == piu::kModeSecret && screen.on_music_screen(), "95197537 abre el modo secreto");
  }
  {
    // 17159395 on the REMIX music screen with one player: REMIXDB; 55555555 brings REMIX back.
    piu::SelectSession session;
    session.players = 1;
    session.stage = 2;
    session.mode = piu::kModeNonstop;
    session.previous_letter = 1;  // An S keeps the fourth REMIX CD of stage 2.
    piu::SelectScreen screen(config, empty, empty, empty, assets, box, session, false);
    for (int i = 0; i < 4 * 12; ++i) screen.step();
    enter_code(screen, "17159395");
    check(session.mode == piu::kModeRemixDouble, "17159395 da REMIXDB");
    enter_code(screen, "13573159");
    check((session.option_words[0] & 0x80) != 0, "13573159 sí vale en REMIXDB");
    enter_code(screen, "55555555");
    check(session.mode == piu::kModeNonstop, "55555555 regresa a REMIX");
  }
  {
    // With two players REMIXDB is not offered.
    piu::SelectSession session;
    session.players = 3;
    session.stage = 2;
    session.mode = piu::kModeNonstop;
    piu::SelectScreen screen(config, empty, empty, empty, assets, box, session, false);
    for (int i = 0; i < 4 * 12; ++i) screen.step();
    enter_code(screen, "17159395");
    check(session.mode == piu::kModeNonstop, "con dos jugadores no hay REMIXDB");
  }
}

// Arrows on screen: the 69 x 69 quads below the receptors.
int arrows_drawn(const piu::DrawList& list) {
  int count = 0;
  const auto& v = list.vertices();
  for (std::size_t q = 0; q + 5 < v.size(); q += 6) {
    const float w = std::fabs(v[q + 1].x - v[q].x);
    const float h = std::fabs(v[q + 2].y - v[q].y);
    if (std::fabs(w - 69.0f) < 0.5f && std::fabs(h - 69.0f) < 0.5f && v[q].y > 40.0f) ++count;
  }
  return count;
}

void test_hidden_and_turned_charts() {
  // 0x8000: only the first row with steps is drawn; the rest still counts.
  piu::GameOptions hidden;
  hidden.option_words = {0x8000, 0};
  piu::Game blind(chart_with_rows({{1.0, 1}, {1.25, 2}}), piu::Bga{}, piu::Bga{}, arrow_assets(), hidden);
  piu::Game plain(chart_with_rows({{1.0, 1}, {1.25, 2}}), piu::Bga{}, piu::Bga{}, arrow_assets(), options_none());
  std::int64_t a = 0, b = 0;
  run_until(blind, a, 100);
  run_until(plain, b, 100);
  piu::DrawList blind_list, plain_list;
  blind.draw(blind_list, 0.0);
  plain.draw(plain_list, 0.0);
  check(arrows_drawn(plain_list) == 2 && arrows_drawn(blind_list) == 1, "con 0x8000 solo se ve la primera fila");
  // 0x80 in Double: each step also appears turned 180 degrees, and stays.
  const auto double_arrows = [](std::uint32_t word) {
    piu::GameOptions options = double_options();
    options.option_words = {word, 0};
    piu::Game game(chart_with_rows({{1.0, 1}}), piu::Bga{}, piu::Bga{}, arrow_assets(), options);
    std::int64_t t = 0;
    run_until(game, t, 100);
    piu::DrawList list;
    game.draw(list, 0.0);
    return arrows_drawn(list);
  };
  check(double_arrows(4) == 1 && double_arrows(0x80 | 4) == 2, "0x80 agrega la flecha girada y deja la original");
}

void test_preview_cuts_the_grade_sounds() {
  piu::StageConfig config;
  config.tracks.resize(4);
  piu::StageMode mode;
  mode.stages = {{{1, 1, "a_1.stf", "a_2.stf"}, {1, 2, "b_1.stf", "b_2.stf"}, {1, 3, "c_1.stf", "c_2.stf"}, {1, 1, "d_1.stf", "d_2.stf"}}};
  mode.stages.push_back(mode.stages[0]);
  config.modes = {mode, mode, mode, mode, mode, mode};
  piu::Assets assets;
  piu::Bga empty;
  piu::CoinBox box;
  box.configure(1, false);
  piu::SelectSession session;
  session.players = 1;
  session.stage = 2;  // Later stages go straight to the music screen.
  piu::SelectScreen screen(config, empty, empty, empty, assets, box, session, false);
  for (int i = 0; i < 4 * 12; ++i) screen.step();  // 11 frames coming in.
  while (screen.sounds().take()) {
  }
  screen.press(1);
  for (int i = 0; i < 16; ++i) screen.step();
  std::vector<int> stopped;
  while (auto call = screen.sounds().take()) {
    if (call->sound == piu::sfx::kStop) stopped.push_back(call->channel);
  }
  check(stopped == std::vector<int>({3, 6}), "el preview corta los canales de la letra");
}

void test_coin_sounds() {
  piu::CoinBox box;
  box.configure(3, false);
  check(box.next_coin_sound() == piu::sfx::kCoin, "moneda normal");
  box.insert();
  box.insert();
  check(box.next_coin_sound() == piu::sfx::kCredit, "la moneda que completa el crédito");
  box.configure(1, false);
  check(box.next_coin_sound() == piu::sfx::kCredit, "con una moneda por crédito siempre completa");
}

void test_results_sounds() {
  // The lower code of the two letters speaks; a side nobody played counts as 0,
  // so it takes two players.
  std::array<piu::ResultPlayer, 2> players{};
  players[0].active = players[1].active = true;
  players[0].grade = 'B';
  players[1].grade = 'C';
  piu::Assets assets;
  piu::ResultsScreen screen(players, assets);
  std::vector<std::pair<int, int>> calls;
  for (int i = 0; i < 240 * 12 && !screen.finished(); ++i) {
    screen.step();
    while (auto call = screen.sounds().take()) calls.emplace_back(call->sound, call->channel);
  }
  const auto count = [&](int sound, int channel) { return std::count(calls.begin(), calls.end(), std::make_pair(sound, channel)); };
  check(count(piu::sfx::kStart, 1) == 6, "una entrada por fila");
  check(count(piu::sfx::kGrade, 2) == 1, "la voz antes de la letra");
  check(count(piu::sfx::kLetterA + 1, 3) == 1 && count(piu::sfx::kVoiceA + 1, 6) == 1, "los dos sonidos de la B");
}

void test_sound_decoder() {
  piu::extract::Bytes table(16, 0);
  table[0] = 255;
  table[12 + 3] = 7;  // Ends at byte 7.
  piu::extract::Bytes silence(8, 0x80);
  const auto sounds = piu::extract::decode_sounds(table, silence);
  check(sounds.size() == 1 && sounds[0].size() == 44 + 32, "un WAV de 16 muestras");
  const auto rate = sounds.empty() ? 0 : sounds[0][24] | sounds[0][25] << 8;
  check(rate == 44100, "FN 255 es 44.1 kHz");
  const auto sample = sounds.empty() ? 1000 : static_cast<std::int16_t>(sounds[0][44 + 2] | sounds[0][45 + 2] << 8);
  check(std::abs(sample) < 200, "la secuencia 8, 0 es silencio");
  check(piu::extract::decode_sounds(table, piu::extract::Bytes(8, 0x77)).empty(), "rechaza datos que saturan");
  check(piu::extract::decode_sounds(table, piu::extract::Bytes(4, 0x80)).empty(), "rechaza una ROM corta");
}

void test_res_container() {
  piu::extract::Bytes data = {'R', 'E', 'S', 0, 1, 0, 0, 0, 1, 0, 0, 0, 3, 0, 0, 0};
  data.resize(16 + 24, 0);
  std::memcpy(&data[16], "A.PTX", 5);
  data[16 + 16] = 3;
  data.insert(data.end(), {7, 8, 9});
  const auto entries = piu::extract::parse_res(data);
  check(entries.has_value(), "entries.has_value()");
  check(entries->size() == 1, "entries->size() == 1");
  check((*entries)[0].name == "A.PTX", "(*entries)[0].name == \"A.PTX\"");
  check(data[(*entries)[0].offset + 2] == 9, "data[(*entries)[0].offset + 2] == 9");
  data.pop_back();
  check(!piu::extract::parse_res(data).has_value(), "!piu::extract::parse_res(data).has_value()");
}

void test_ptx_all_zero_block_is_mid_gray() {
  // One 8x8 block, three planes: DC category 0 and end of block in each.
  const piu::extract::Bytes data = {'P', 'T', 'X', 0, 0, 1, 1, 0, 1, 0, 0x81, 0, 50, 0, 0, 0, 0x28, 0x00, 0x00};
  const auto image = piu::extract::decode_ptx(data.data(), data.size());
  check(image.has_value(), "image.has_value()");
  check(image->width == 8 && image->height == 8 && image->channels == 3, "image->width == 8 && image->height == 8 && image->channels == 3");
  check(image->pixels.size() == 8 * 8 * 3, "image->pixels.size() == 8 * 8 * 3");
  for (std::uint8_t value : image->pixels) check(value == 128, "value == 128");
  check(!piu::extract::decode_ptx(data.data(), 8).has_value(), "!piu::extract::decode_ptx(data.data(), 8).has_value()");
}

void test_png_decoder_and_bezel_window() {
  // A 40x30 frame, opaque, with a see-through window from (8, 5) to (32, 25) and a soft edge.
  piu::extract::Bytes pixels(40 * 30 * 4, 0);
  for (int y = 0; y < 30; ++y) {
    for (int x = 0; x < 40; ++x) {
      std::uint8_t* p = &pixels[static_cast<std::size_t>((y * 40 + x) * 4)];
      p[0] = static_cast<std::uint8_t>(x * 6);
      p[1] = static_cast<std::uint8_t>(y * 8);
      p[2] = 77;
      const bool inside = x >= 8 && x < 32 && y >= 5 && y < 25;
      const bool edge = inside && (x == 8 || y == 5);
      p[3] = inside ? (edge ? 120 : 0) : 255;
    }
  }
  const auto png = piu::extract::encode_png(40, 30, 4, pixels);
  const auto image = piu::decode_png(png.data(), png.size());
  check(image && image->width == 40 && image->height == 30, "decode_png lee el tamaño");
  check(image && image->pixels == pixels, "decode_png da los mismos pixeles");
  const auto hole = image ? piu::find_bezel_hole(*image) : std::nullopt;
  check(hole && std::fabs(hole->left - 8.0f / 40.0f) < 1e-6f && std::fabs(hole->right - 32.0f / 40.0f) < 1e-6f,
        "la ventana del bisel va de x 8 a 32");
  check(hole && std::fabs(hole->top - 5.0f / 30.0f) < 1e-6f && std::fabs(hole->bottom - 25.0f / 30.0f) < 1e-6f,
        "la ventana del bisel va de y 5 a 25");
  check(!piu::decode_png(png.data(), png.size() - 20).has_value(), "rechaza un PNG cortado");

  // An opaque middle has no window: the CRT then has black bars.
  for (std::size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
  const auto solid = piu::extract::encode_png(40, 30, 4, pixels);
  const auto solid_image = piu::decode_png(solid.data(), solid.size());
  check(solid_image && !piu::find_bezel_hole(*solid_image).has_value(), "sin ventana no hay bisel");
}

void test_png_is_stored_rgb() {
  const piu::extract::Bytes pixels = {1, 2, 3};
  const auto png = piu::extract::encode_png(1, 1, 3, pixels);
  const piu::extract::Bytes big(70000 * 4, 7);
  const auto large = piu::extract::encode_png(350, 200, 4, big);
  const auto read_back = piu::extract::decode_stored_png(large.data(), large.size());
  check(read_back && read_back->width == 350 && read_back->channels == 4 && read_back->pixels == big, "lee los PNG del extractor");
  check(!piu::extract::decode_stored_png(png.data(), 7).has_value(), "rechaza un PNG cortado");
  check(png[0] == 0x89 && png[1] == 'P', "png[0] == 0x89 && png[1] == 'P'");
  check(png[16 + 3] == 1 && png[20 + 3] == 1, "png[16 + 3] == 1 && png[20 + 3] == 1");  // Width and height.
  check(png[24] == 8 && png[25] == 2, "png[24] == 8 && png[25] == 2");          // 8-bit RGB.
  // The zlib header, a final stored block of 4 bytes, then filter and pixels.
  const std::size_t idat = 8 + 25 + 8;
  check(png[idat] == 0x78 && png[idat + 2] == 1 && png[idat + 3] == 4, "png[idat] == 0x78 && png[idat + 2] == 1 && png[idat + 3] == 4");
  check(png[idat + 7] == 0 && png[idat + 8] == 1 && png[idat + 10] == 3, "png[idat + 7] == 0 && png[idat + 8] == 1 && png[idat + 10] == 3");
}

void test_res_scoped_assets() {
  // 2nd: each BGA reads from its own .RES.
  check(piu::scoped_key("ANDAMIRO", "Logo_A.TGA") == "andamiro/logo_a", "clave con su .RES");
  check(piu::scoped_key("", "gamescr.spr") == "gamescr", "clave sin .RES");
  check(piu::layer_kind("logo_a.tga") == piu::LayerKind::kTexture, "capa .tga es textura");
  check(piu::layer_kind("arrow.spr") == piu::LayerKind::kSprite, "capa .spr es sprite");
  check(piu::layer_kind(" yhfa1f.spr") == piu::LayerKind::kNeverFound, "el espacio inicial no se encuentra");

  const std::optional<piu::Bga> bga = piu::parse_bga(
      "{\"source\":\"ANDAMIRO.BGA\",\"strt\":0,\"layers\":[{\"index\":3,\"name\":\"two.spr\",\"keys\":["
      "{\"tick\":0,\"visible\":1,\"x\":0,\"y\":0,\"pivot_x\":0,\"pivot_y\":0,\"scale\":1,\"rotation\":0,\"red\":1,\"green\":1,\"blue\":1,\"alpha\":1},"
      "{\"tick\":100,\"visible\":1,\"x\":0,\"y\":0,\"pivot_x\":0,\"pivot_y\":0,\"scale\":1,\"rotation\":0,\"red\":1,\"green\":1,\"blue\":1,\"alpha\":1}]},"
      "{\"index\":4,\"name\":\" hidden.spr\",\"keys\":[{\"tick\":0,\"visible\":1,\"x\":0,\"y\":0,\"pivot_x\":0,\"pivot_y\":0,\"scale\":1,\"rotation\":0,\"red\":1,\"green\":1,\"blue\":1,\"alpha\":1}]}]}");
  check(bga && bga->container == "andamiro", "el BGA sabe de que .RES viene");
  if (!bga) return;
  piu::Assets assets;
  piu::request_bga_assets(*bga, assets);
  const std::optional<std::string> first = assets.next_request();
  check(first && *first == "spr:andamiro/two" && !assets.next_request(), "pide el sprite en su .RES y omite el del espacio");
  assets.set_sprite("andamiro/two", "TYPE TILE\nT a 0 0 8 8 0 0 8 8\nT b 8 0 8 8 0 0 8 8\n");
  const std::optional<std::string> a = assets.next_request();
  const std::optional<std::string> b = assets.next_request();
  check(a && b && *a == "tex:andamiro/a" && *b == "tex:andamiro/b", "las texturas del sprite salen del mismo .RES");
  assets.set_texture("andamiro/a", {5, 8, 8});
  assets.set_texture("andamiro/b", {6, 8, 8});
  std::vector<std::string> missing;
  piu::BgaPlayer player(*bga, assets, missing);
  check(missing.empty(), "nada falta");
  piu::DrawList list;
  player.draw(list, 10.0f, 1.0f);
  check(list.batches().size() == 2 && list.batches()[0].texture == 6 && list.batches()[1].texture == 5,
        "TILE dibuja del ultimo recorte al primero");
}

void test_bga_and_chart_json() {
  piu::extract::Bytes bga = {'B', 'G', 'A', 0, 100, 0, 0, 0, 3, 0, 0, 0, 44, 1, 0, 0};
  bga.resize(16 + 40 * 68, 0);
  std::memcpy(&bga[16], "layer", 5);
  bga[16 + 64] = 1;
  piu::extract::Bytes key(44, 0);
  key[0] = 60;
  key[2] = 1;
  bga.insert(bga.begin() + 16 + 68, key.begin(), key.end());
  const std::string json = piu::extract::bga_to_json(bga, "x.bga");
  check(piu::Json::parse(json).has_value(), "piu::Json::parse(json).has_value()");
  check(json.find("\"strt\":300") != std::string::npos, "json.find(\"\\\"strt\\\":300\") != std::string::npos");
  check(json.find("\"time_s\":4") != std::string::npos, "json.find(\"\\\"time_s\\\":4\") != std::string::npos");
  check(json.find("\"name\":\"layer\"") != std::string::npos, "json.find(\"\\\"name\\\":\\\"layer\\\"\") != std::string::npos");
  check(piu::extract::bga_to_json({1, 2}, "x.bga").empty(), "piu::extract::bga_to_json({1, 2}, \"x.bga\").empty()");
  bga.resize(bga.size() + 10 * 68, 0);  // The 2nd's 50-layer files.
  check(!piu::extract::bga_to_json(bga, "x.bga").empty(), "50 layers");
  bga.resize(bga.size() + 5, 0);
  check(piu::extract::bga_to_json(bga, "x.bga").empty(), "trailing bytes after 50 layers");

  piu::extract::Bytes stf(28952, 0);
  const float bpm = 120.0f;
  std::memcpy(&stf[252 + 4], &bpm, 4);
  stf[252 + 12] = 4;
  stf[252 + 20] = 7;
  stf[252 + 24] = 100;
  for (std::size_t row = 0; row < 2048; ++row) std::memset(&stf[0x118 + row * 14], '0', 13);
  stf[0x118 + 2 * 14 + 1] = '1';
  const std::string chart = piu::extract::stf_to_json(stf, "x.stf");
  check(piu::Json::parse(chart).has_value(), "piu::Json::parse(chart).has_value()");
  check(chart.find("\"cd_track\":7") != std::string::npos, "chart.find(\"\\\"cd_track\\\":7\") != std::string::npos");
  check(chart.find("\"first_row_time_s\":1.065") != std::string::npos, "chart.find(\"\\\"first_row_time_s\\\":1.065\") != std::string::npos");
  check(chart.find("\"row\":2,\"time_s\":1.315") != std::string::npos, "chart.find(\"\\\"row\\\":2,\\\"time_s\\\":1.315\") != std::string::npos");
  check(chart.find("\"pad_left\":\"01000\"") != std::string::npos, "chart.find(\"\\\"pad_left\\\":\\\"01000\\\"\") != std::string::npos");
}

// 2nd stage.cfg in miniature: SINGLE has 7 stages, DOUBLE 4, REMIX 2, HIDDEN 1.
piu::StageConfig second_config() {
  piu::StageConfig config;
  config.cd_offset = 5;
  config.cd_preview_offset = 33;
  config.tracks.resize(30);
  for (std::size_t i = 0; i < config.tracks.size(); ++i) config.tracks[i] = {"b" + std::to_string(i), "tit" + std::to_string(i)};
  const auto song = [](int level, int cd, const std::string& name) {
    piu::StageSong s;
    s.level = level;
    s.cd_id = cd;
    s.name = name;
    return s;
  };
  const auto block = [&](const std::string& prefix, int stages) {
    piu::StageMode mode;
    mode.name = prefix;
    for (int st = 0; st < stages; ++st) {
      std::vector<piu::StageSong> list;
      for (int i = 0; i < 4; ++i) list.push_back(song(1 + i, 1 + st * 4 + i, prefix + std::to_string(st) + std::to_string(i)));
      mode.stages.push_back(list);
    }
    return mode;
  };
  config.modes = {block("s", 7), block("d", 4), block("r", 2), block("r", 2), block("h", 1)};
  return config;
}

void test_two_cd_screen() {
  // 2nd: Battle, the secret mode and EVENT pick from two CDs at a time.
  using Event = piu::SelectScreen::Event;
  piu::StageConfig config = second_config();
  config.browse_count = 28;
  config.event_browse_count = 60;
  piu::Assets assets;
  piu::Bga empty;
  piu::CoinBox box;
  box.configure(1, false);
  const auto loops = [](piu::SelectScreen& screen, int count) {
    for (int i = 0; i < count * 4; ++i) screen.step();
  };
  const auto drain = [](piu::SelectScreen& screen) {
    std::vector<Event> events;
    while (auto event = screen.take_event()) events.push_back(*event);
    return events;
  };
  const auto sounds = [](piu::SelectScreen& screen) {
    std::vector<piu::SoundCall> calls;
    while (auto call = screen.sounds().take()) calls.push_back(*call);
    return calls;
  };
  piu::SelectSession session;
  session.players = 3;
  session.stage = 1;
  piu::SelectScreen screen(config, empty, empty, empty, assets, box, session, true);
  check(session.mode == piu::kModeEvent, "EVENT empieza en la lista de dos CDs");
  check(screen.slot_song(0).cd_id == 1 && screen.slot_song(1).cd_id == 2 && !screen.song_present(2),
        "la lista empieza con las dos primeras de SINGLE");
  loops(screen, 12);
  drain(screen);
  sounds(screen);
  // Down-right: the next two songs; the old page moves to slots 2 and 3.
  screen.press(4);
  loops(screen, 1);
  screen.release(4);
  check(screen.slot_song(0).cd_id == 3 && screen.slot_song(1).cd_id == 4, "abajo a la derecha avanza dos canciones");
  check(screen.slot_song(2).cd_id == 1 && screen.slot_song(3).cd_id == 2, "la página anterior sale por las ranuras 2 y 3");
  // Down-left twice: back to the start, then round to the end of the 60 of EVENT,
  // which is REMIXDB's 2nd stage, songs 3 and 4.
  screen.press(0);
  loops(screen, 1);
  screen.press(0);
  loops(screen, 1);
  screen.release(0);
  check(screen.slot_song(0).name == "r12" && screen.slot_song(1).name == "r13", "EVENT da la vuelta en la canción 60");
  // Held down-right: it moves again every 29 frames, with sound 0x10 on channel 4.
  screen.press(4);
  loops(screen, 29);
  check(screen.slot_song(0).cd_id == 1, "pisar una vez avanza una página");
  sounds(screen);
  loops(screen, 1);
  check(screen.slot_song(0).cd_id == 3, "sostener la flecha la mueve otra vez");
  bool browse_sound = false;
  for (const piu::SoundCall& call : sounds(screen)) browse_sound = browse_sound || (call.sound == 0x10 && call.channel == 4);
  check(browse_sound, "el avance solo suena con el efecto 0x10");
  screen.release(4);
  loops(screen, 40);
  check(screen.slot_song(0).cd_id == 3, "al soltar deja de avanzar");
  // Back to the REMIXDB page and choose its first CD: the chart is _db.
  for (int i = 0; i < 2; ++i) {
    screen.press(0);
    loops(screen, 1);
    screen.release(0);
  }
  screen.press(1);
  loops(screen, 1);
  screen.press(1);
  loops(screen, 1);
  loops(screen, 31);
  const std::vector<Event> events = drain(screen);
  check(std::find(events.begin(), events.end(), Event::kNeedTitle) != events.end(), "elegir un CD de la lista lleva al título");
  check(screen.chart_name() == "r12_db", "en EVENT una página de REMIXDB toca _db");
  check(piu::mode_flag(session) == 0x804 && piu::play_players(session) == 3, "EVENT en REMIXDB lleva 0x804");
  piu::SelectSession double_page = session;
  double_page.browse_list = 1;
  check(piu::mode_flag(double_page) == 4 && piu::play_players(double_page) == 1, "EVENT en DOUBLE juega solo el jugador 1");

  // Battle: 28 songs (SINGLE only), the locked ones hidden behind counter 0, 60 seconds.
  piu::SelectSession battle;
  battle.players = 3;
  battle.stage = 2;
  battle.mode = piu::kModeBattle;
  std::array<int, 2> counters{};
  piu::SelectScreen browse(config, empty, empty, empty, assets, box, battle, false, 4, &counters);
  loops(browse, 12);
  browse.press(0);
  loops(browse, 1);
  browse.release(0);
  check(browse.slot_song(0).name == "s62" && !browse.song_present(1), "Battle da la vuelta en la 28 y esconde la canción bloqueada");
  check(piu::mode_flag(battle) == 0x400, "Battle lleva 0x400");
  loops(browse, 3500);
  bool confirmed = false;
  for (const piu::SoundCall& call : sounds(browse)) confirmed = confirmed || call.sound == 4;
  check(!confirmed, "Battle espera 60 segundos");
  loops(browse, 60);
  for (const piu::SoundCall& call : sounds(browse)) confirmed = confirmed || call.sound == 4;
  check(confirmed, "al acabarse los 60 segundos se confirma");
}

void test_second_music_screen() {
  using Event = piu::SelectScreen::Event;
  const piu::StageConfig config = second_config();
  piu::Assets assets;
  piu::Bga empty;
  piu::CoinBox box;
  box.configure(1, false);
  const auto loops = [](piu::SelectScreen& screen, int count) {
    for (int i = 0; i < count * 4; ++i) screen.step();
  };
  const auto drain = [](piu::SelectScreen& screen) {
    std::vector<Event> events;
    while (auto event = screen.take_event()) events.push_back(*event);
    return events;
  };

  piu::SelectSession session;
  session.players = 1;
  session.stage = 2;
  piu::SelectScreen screen(config, empty, empty, empty, assets, box, session, false);
  check(drain(screen) == std::vector<Event>({Event::kStopMusic}), "la musica empieza callada");
  // 4 per frame while it comes in, until 42; no pick in the meantime.
  screen.press(1);
  loops(screen, 11);
  check(drain(screen).empty(), "mientras entra no se elige");
  screen.press(1);  // Up left: the first CD.
  loops(screen, 1);
  check(drain(screen) == std::vector<Event>({Event::kStopMusic}), "elegir corta el CD");
  loops(screen, 19);
  check(drain(screen).empty(), "el preview espera 20 cuadros");
  loops(screen, 1);
  check(drain(screen) == std::vector<Event>({Event::kPreview}) && screen.track() == 5 + 33, "preview: CD_ID + 33");
  screen.press(1);
  loops(screen, 1);
  // The pick clears before the confirm, so the preview stops too.
  check(drain(screen) == std::vector<Event>({Event::kStopMusic}), "confirmar corta el preview");
  // It draws t = 1 to 31, the first one on the frame of the confirm.
  loops(screen, 29);
  check(drain(screen).empty(), "la salida dura 31 cuadros");
  loops(screen, 1);
  check(drain(screen) == std::vector<Event>({Event::kStopMusic, Event::kNeedTitle}), "luego para el CD y pide el titulo");
  check(session.previous_song == 0 && screen.song().name == "s10", "segunda etapa de SINGLE, primer CD");
  check(screen.chart_name() == "s10_1", "un jugador: _1");
  check(screen.title_textures() == std::vector<std::string>({"tit5_1", "tit5_2", "tit5_3", "tit5_4", "tit5_5"}), "titulo en cinco partes");
  for (int i = 1; i <= 5; ++i) assets.set_texture("title/tit5_" + std::to_string(i), {static_cast<unsigned>(10 + i), 256, 256});
  screen.title_ready(assets);
  piu::DrawList card;
  screen.draw(card);
  check(card.vertices().size() / 6 == 6, "seis piezas forman la pantalla de 640 x 480");
  for (int i = 0; i < 99 * 4; ++i) screen.step();
  check(drain(screen).empty(), "el titulo dura 100 cuadros");
  for (int i = 0; i < 4; ++i) screen.step();
  check(drain(screen) == std::vector<Event>({Event::kDone}), "luego empieza la cancion");

  // Lists.
  std::array<int, 2> counters{};
  const auto present = [&](int mode, int stage, int previous, int letter, int stage_number) {
    piu::SelectSession s;
    s.players = 1;
    s.stage = stage;
    s.mode = mode;
    s.previous_song = previous;
    s.previous_letter = letter;
    piu::SelectScreen sc(config, empty, empty, empty, assets, box, s, false, stage_number, &counters);
    std::string out;
    for (int slot = 0; slot < 4; ++slot) out += sc.song_present(slot) ? "x" : "-";
    return out;
  };
  check(present(piu::kModeEasy, 2, 2, 2, 4) == "xxxx", "SINGLE 2: con A en la tercera, cuatro CDs");
  check(present(piu::kModeHard, 2, 0, 3, 4) == "xxx-", "el SINGLE de la derecha borra la cuarta del bloque 5 sin el contador");
  check(counters[0] == 1, "B o mejor en la primera canción sube el contador 0");
  counters[0] = 30;
  check(present(piu::kModeHard, 2, 9, 6, 4) == "xxxx", "con el contador en 30 vuelve");
  counters = {};
  check(present(piu::kModeDouble, 4, 0, 1, 4) == "-xx-", "la etapa extra de Double sin contadores");
  check(present(piu::kModeNonstop, 2, 3, 2, 4) == "xxx-", "REMIX 2 sin S borra la cuarta");
  check(present(piu::kModeNonstop, 2, 3, 1, 4) == "xxxx", "REMIX 2 con S la deja");
  check(present(piu::kModeDouble, 5, 0, 1, 4) == "----", "fuera de la tabla no hay CDs");

  // The launcher's "Unlock hidden songs": every condition counts as met, and the saved
  // counters do not move.
  const auto unlocked = [&](int mode, int stage, int previous, int letter, bool all = true, bool final_audition = false) {
    piu::SelectSession s;
    s.players = 1;
    s.stage = stage;
    s.mode = mode;
    s.previous_song = previous;
    s.previous_letter = letter;
    piu::SelectScreen sc(config, empty, empty, empty, assets, box, s, false, 4, &counters, all, final_audition);
    std::string out;
    for (int slot = 0; slot < 4; ++slot) out += sc.song_present(slot) ? "x" : "-";
    return std::make_pair(out, sc.slot_song(3).name);
  };
  counters = {};
  check(unlocked(piu::kModeEasy, 2, 0, 6).second == "s13", "desbloqueado: SINGLE 2 conserva su cuarta canción");
  check(unlocked(piu::kModeEasy, 2, 0, 6, false, true) == std::make_pair(std::string("xxxx"), std::string("h00")),
        "Final Audition: SINGLE 2 trae la canción de HIDDEN sin la A");
  check(unlocked(piu::kModeEasy, 3, 0, 6, false, true).second == "s23", "Final Audition solo cambia la etapa 2");
  check(unlocked(piu::kModeHard, 2, 0, 6, false, true).first == "xxx-", "Final Audition sola no desbloquea lo demás");
  check(unlocked(piu::kModeHard, 2, 0, 3).first == "xxxx", "desbloqueado: el bloque 5 trae su cuarta");
  check(unlocked(piu::kModeHard, 4, 9, 6).first == "xxxx", "desbloqueado: el bloque 7 trae su cuarta");
  check(unlocked(piu::kModeDouble, 4, 0, 6).first == "xxxx", "desbloqueado: la etapa extra de Double completa");
  check(unlocked(piu::kModeNonstop, 2, 3, 2).first == "xxxx", "desbloqueado: REMIX 2 sin S deja la cuarta");
  check(counters == (std::array<int, 2>{0, 0}), "desbloqueado: los contadores guardados no cambian");
  check(present(piu::kModeHard, 2, 9, 6, 4) == "xxx-", "sin desbloquear vuelve a lo normal");

  // The chart of each case.
  piu::SelectSession couple;
  couple.players = 3;
  couple.stage = 2;
  piu::SelectScreen two(config, empty, empty, empty, assets, box, couple, false);
  loops(two, 12);
  two.press(3);  // Up right: the second CD.
  loops(two, 1);
  two.press(3);
  loops(two, 33);
  check(two.chart_name() == "s11_2", "dos jugadores: _2");
  couple.option_words[1] = 0x1000;
  check(two.chart_name() == "s11_1", "con copia: _1");
  couple.mode = piu::kModeDouble;
  check(two.chart_name() == "s11_db", "Double: _db");
}

void test_second_credit_end() {
  const auto ends = [](int mode, int stage, std::array<int, 2> letters, int joined, bool extra = false) {
    piu::SelectSession session;
    session.mode = mode;
    session.stage = stage;
    session.extra_stage = extra;
    const bool over = piu::credit_ends(0, 4, session, letters, joined);
    return std::make_pair(over, session.extra_stage);
  };
  check(!ends(piu::kModeEasy, 1, {3, 0}, 1).first, "SINGLE sigue tras la etapa 1");
  check(ends(piu::kModeEasy, 1, {6, 0}, 1).first, "una F sola termina");
  check(!ends(piu::kModeEasy, 1, {6, 2}, 3).first, "en pareja una F no basta");
  check(ends(piu::kModeEasy, 1, {6, 6}, 3).first, "dos F terminan");
  check(ends(piu::kModeEasy, 4, {1, 0}, 1).first, "STAGE NUMBER termina");
  check(ends(piu::kModeNonstop, 2, {1, 0}, 1).first, "REMIX dura dos etapas");
  check(ends(piu::kModeDouble, 3, {2, 0}, 1).first, "Double termina en la 3 sin S");
  const auto extra = ends(piu::kModeDouble, 3, {1, 0}, 1);
  check(!extra.first && extra.second, "una S en la 3 de Double da la etapa extra");
  check(ends(piu::kModeDouble, 4, {1, 0}, 1, true).first, "la etapa extra es la última");
  check(ends(piu::kModeDouble, 1, {6, 0}, 1).first, "en Double una F termina");
  // Battle: only BATTLE STAGE NUMBER ends it (2 by default).
  check(!ends(piu::kModeBattle, 1, {6, 6}, 3).first, "Battle sigue antes de su última etapa");
  check(ends(piu::kModeBattle, 2, {2, 2}, 3).first, "Battle termina en BATTLE STAGE NUMBER");
  piu::SelectSession event;
  event.stage = 1;
  check(piu::credit_ends(1, 4, event, {1, 0}, 1), "EVENT termina tras cada canción");
}

// Synthetic dancer files: one triangle on bone 0, 20 bones under it, clips of 10 frames
// whose root moves 2 units in x per frame of the file.
namespace dancer_files {
void put_u32(std::string& out, std::uint32_t v) { out.append(reinterpret_cast<const char*>(&v), 4); }
void put_f32(std::string& out, float v) { out.append(reinterpret_cast<const char*>(&v), 4); }
void put_name(std::string& out, const std::string& name, std::size_t size) {
  std::string field = name;
  field.resize(size, '\0');
  out += field;
}
piu::DancerFiles make() {
  piu::DancerFiles files;
  std::string& m = files.model;
  for (std::uint32_t v : {3u, 3u, 0u, 0u, 1u, 1u}) put_u32(m, v);
  m.append(36, '\0');
  for (float v : {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}) put_f32(m, v);
  for (float v : {0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f}) put_f32(m, v);
  for (std::uint32_t v : {0u, 1u, 2u, 0u, 1u, 2u}) put_u32(m, v);
  m.append(12, '\0');
  put_u32(m, 1);
  std::string block(84, '\0');
  std::memcpy(&block[0x14], "PJS_R01", 7);
  m += block;
  put_name(m, "body", 64);
  put_u32(m, 0);
  put_u32(m, 1);
  files.materials = "3\nPJS_R01.tga     PJS_R01\nNONSPOT.TGA\t\tNONSTOP_SPOTLIGHT\nNONLIGHT.TGA\tNONSTOP_NORMALLIGHT\n";

  std::string& c = files.links;
  for (int bone = 0; bone < 20; ++bone) {
    if (bone == 0) {
      put_u32(c, 3);
      for (std::uint32_t v : {0u, 1u, 2u}) put_u32(c, v);
    } else {
      put_u32(c, 0);
    }
    // The first matrix and point are rewritten by the pose; only the second ones bend.
    for (int i = 0; i < 19; ++i) put_f32(c, 99.0f);
    for (int i = 0; i < 16; ++i) put_f32(c, i % 5 == 0 ? 1.0f : 0.0f);
    for (int i = 0; i < 3; ++i) put_f32(c, 0.0f);
  }
  put_u32(c, 0);
  c.append(200 * 4, '\0');

  const std::uint16_t keys = 9601;
  files.camera.append(reinterpret_cast<const char*>(&keys), 2);
  for (int k = 0; k < keys; ++k) {
    for (float v : {0.0f, 0.0f, 30.0f, 0.0f, 0.0f, 0.0f}) put_f32(files.camera, v);
  }

  for (const char* name : {"b06", "b07", "b11", "b14", "b15", "b16", "b17", "b18", "b19", "b20", "b21", "b22", "b23", "b25", "b31", "b33"}) {
    std::string mcf;
    for (std::uint32_t v : {20u, 10u, 20u}) put_u32(mcf, v);
    for (int b = 0; b < 20; ++b) put_name(mcf, "n" + std::to_string(b), 32);
    for (int b = 0; b < 20; ++b) put_name(mcf, b == 0 ? "GLOBAL" : "n0", 32);
    for (int b = 0; b < 20; ++b) {
      put_u32(mcf, static_cast<std::uint32_t>(b));
      put_name(mcf, "n" + std::to_string(b), 32);
      for (int i = 0; i < 7; ++i) put_f32(mcf, 50.0f);  // replaced by the .SKI
    }
    for (int f = 0; f < 10; ++f) {
      for (int b = 0; b < 20; ++b) {
        for (int i = 0; i < 6; ++i) put_f32(mcf, b == 0 && i == 0 ? 2.0f * static_cast<float>(f) : 0.0f);
      }
    }
    std::string ski;
    for (int b = 0; b < 20; ++b) {
      put_u32(ski, static_cast<std::uint32_t>(b));
      put_name(ski, "n" + std::to_string(b), 32);
      for (int i = 0; i < 7; ++i) put_f32(ski, b == 0 && i == 1 ? 1.0f : 0.0f);
    }
    files.motions[std::string(name) + ".mcf"] = mcf;
    files.motions[std::string(name) + ".ski"] = ski;
  }
  return files;
}
}  // namespace dancer_files

void test_dancer() {
  check(piu::Dancer::set_for_chart("mix3_1") == 2 && piu::Dancer::set_for_chart("mix7_db") == 6 &&
            piu::Dancer::set_for_chart("ignit_1") == 0,
        "el 4.º carácter del chart elige el juego de baile");
  std::optional<piu::Dancer> loaded = piu::Dancer::load(dancer_files::make());
  check(loaded.has_value(), "el bailarín se lee");
  if (!loaded) return;
  piu::Dancer& dancer = *loaded;
  dancer.begin_song(0);
  check(dancer.clip_frames(0) == 5, "solo se guardan los cuadros pares");
  dancer.frame();
  check(dancer.counter() == 1 && near(dancer.posed()[1][0], 1.0, 1e-5) && near(dancer.posed()[1][1], 1.0, 1e-5),
        "el .SKI pone la pose base");
  dancer.frame();
  dancer.frame();
  // Counter 3 is stored frame 1, the file's frame 2: x moves 4 x 0.5.
  check(near(dancer.posed()[0][0], 2.0, 1e-5), "el torso se mueve con la mitad de su x");
  for (int i = 0; i < 7; ++i) dancer.frame();
  check(dancer.clip() == 1 && dancer.counter() == 1, "pasado el último cuadro sigue el siguiente clip");
  bool plan = false;
  for (int start : {0, 301, 601, 901, 1201, 1501, 1801, 2101, 2401, 2701, 3001, 3301, 3601, 3901, 4201, 4501, 5001,
                    5301, 5601, 5901, 6201, 6501, 6801, 7101, 7401, 8001, 8301, 8601, 8901, 9201}) {
    plan = plan || dancer.camera_key() == start + 1;
  }
  check(plan, "el cambio de clip corta a un plano de cámara al azar");
  // A new song starts on its first clip, the counter goes on.
  dancer.frame();
  dancer.begin_song(1);
  check(dancer.clip() == 0 && dancer.counter() == 2, "la canción nueva empieza en su primer clip");

  piu::Assets assets;
  dancer.request_assets(assets);
  int asked = 0;
  while (auto request = assets.next_request()) {
    ++asked;
    assets.set_texture(request->substr(4), {5, 256, 256});
  }
  check(asked == 3, "pide pjs_r01, nonspot y nonlight");
  dancer.resolve(assets);
  piu::DancerLights lights;
  piu::DrawList list;
  dancer.draw(list, lights);
  check(list.mesh_vertices().size() == 3 * 3, "apagadas, solo el modelo y el foco que gira");
  lights.trigger(0);
  piu::DrawList lit;
  dancer.draw(lit, lights);
  check(lit.mesh_vertices().size() == (3 + 34 * 2) * 3, "la pared del frente trae 34 focos");
}

void test_dancer_lights() {
  piu::DancerLights lights;
  check(lights.size(3) == 0.0f, "las luces empiezan apagadas");
  lights.trigger(3);
  check(near(lights.size(3), 3.0, 1e-6), "al encenderse miden 3");
  lights.tick();
  check(near(lights.size(3), 2.7, 1e-5), "y bajan una décima por cuadro");
  for (int i = 0; i < 9; ++i) lights.tick();
  check(!lights.timers[3].active && lights.size(3) == 0.0f, "a los 10 cuadros se apagan");
}

void test_stage_cues() {
  const std::optional<piu::Chart> chart = piu::parse_chart(
      R"({"row_seconds":0.25,"steps":[{"row":5,"time_s":1.25,"pad_left":"00000","pad_right":"00000","extra":"100"},)"
      R"({"row":6,"time_s":1.5,"pad_left":"10000","pad_right":"00000","extra":"001"}]})");
  check(chart && chart->cues.size() == 7 && chart->cues[5] == 1 && chart->cues[6] == 2 && chart->rows.size() == 1,
        "las marcas de luz se guardan aunque la fila no tenga pasos");
  // Column 10 cuts the dancer's camera in any song.
  std::optional<piu::Dancer> dancer = piu::Dancer::load(dancer_files::make());
  if (!chart || !dancer) return;
  for (int i = 0; i < 3; ++i) dancer->frame();
  piu::GameOptions options;
  options.dancer = &*dancer;
  piu::Game game(*chart, piu::Bga{}, piu::Bga{}, arrow_assets(), options);
  std::int64_t tick = 0;
  run_until(game, tick, tick_at(1.25, 1));
  check(dancer->camera_key() == 3, "antes de la marca la cámara sigue igual");
  run_until(game, tick, tick_at(1.5, 1));
  check(dancer->camera_key() != 3, "la marca de la columna 10 corta la cámara");
}

int main() {
  test_clock_has_no_drift();
  test_clock_skips_suspended_time();
  test_clock_follows_audio();
  test_json();
  test_chart_parse();
  test_bga_pose();
  test_sprite_and_asset_names();
  test_auto_play();
  test_row_zero_and_counts();
  test_each_judgment_band();
  test_second_gameplay_rules();
  test_margin_changes_bands();
  test_late_miss();
  test_row_needs_all_panels();
  test_short_tap_is_not_lost();
  test_press_expires_after_a_few_frames();
  test_press_counts_within_window();
  test_combo_bonus_and_miss_penalty();
  test_missing_assets_are_reported();
  test_draw_matches_expected_geometry();
  test_double_is_one_player_with_ten_columns();
  test_receptor_effects_and_judgment_text();
  test_players_keep_separate_stats();
  test_grades();
  test_finishes_after_ending();
  test_life_changes_and_clamps();
  test_failure_after_long_danger();
  test_failure_hides_the_song_bga();
  test_scene_flight();
  test_stage_one_cannot_fail();
  test_coins();
  test_frame_limiter_holds_60_fps();
  test_display_swap_interval();
  test_results_hold_keeps_the_last_counted_frame();
  test_calibration();
  test_results_screen();
  test_ending_clip_time();
  test_stage_break();
  test_modifiers();
  test_please_wait_and_icons();
  test_demo_autoplay();
  test_stage_cfg();
  test_select_screen();
  test_second_music_screen();
  test_two_cd_screen();
  test_dancer();
  test_dancer_lights();
  test_stage_cues();
  test_second_credit_end();
  test_event_mode_selection();
  test_key_map();
  test_sound_test_goes_silent_on_exit();
  test_second_player_turns_double_into_battle();
  test_attract_loop();
  test_io_panels_match_their_boxes();
  test_service_menu();
  test_service_menu_rows_and_colors();
  test_chart_margin_table();
  test_life_bar_alternates_per_drawn_frame();
  test_two_life_bars_blink_together();
  test_demo_label_is_bright_with_the_left_bar();
  test_battle_plays_player_one_steps_on_both_pads();
  test_battle_knot_follows_the_pulls();
  test_battle_bar_carries_over_stages();
  test_battle_cannot_fail_and_ends_together();
  test_battle_results_show_win_and_lose();
  test_results_stay_dark_after_closing();
  test_sprite_edges_stay_inside_their_tile();
  test_battle_needs_two_players();
  test_codes_of_the_second();
  test_secret_codes_change_the_mode();
  test_hidden_and_turned_charts();
  test_preview_cuts_the_grade_sounds();
  test_coin_sounds();
  test_results_sounds();
  test_sound_decoder();
  test_res_container();
  test_ptx_all_zero_block_is_mid_gray();
  test_png_is_stored_rgb();
  test_png_decoder_and_bezel_window();
  test_bga_and_chart_json();
  test_res_scoped_assets();
  if (failures == 0) std::printf("OK\n");
  return failures == 0 ? 0 : 1;
}
