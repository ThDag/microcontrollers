#include "Freefall.h"
#include "App.h"
#include "Icons.h"
#include "TiltGame.h"
#include "Ui.h"
#include <initializer_list>

namespace {
using namespace Freefall;
constexpr int White = SSD1306_WHITE, Black = SSD1306_BLACK;
constexpr char BestKey[] = "ffScore", LevelKey[] = "ffLevel", WinsKey[] = "ffWins";
constexpr float Rad = 0.017453f;

TiltGame game;
Game run;
bool record;
uint32_t best, deepest, wins; // deepest: levels cleared in one fall

// ---- Effects ----

struct Bit { float x, y, vx, vy; int16_t life; uint8_t size; };
struct Ring { float x, y; int16_t age, life; uint8_t radius; bool filled; };
struct Effects {
  Bit bits[56];
  Ring rings[8];
  uint32_t seen;
  float shake;
  int32_t invert, muzzle, beamMs, empty, banner, popMs;
  int beamX, beamY, beamLength, bannerValue;
  bool healed;
  float scarfX[5], scarfY[5];
  bool fired, stomped; // lessons learned
} fx;

int chance(int limit) {
  static Random dice(99);
  return dice.below(limit);
}

void burst(float x, float y, int count, int speed, int size, int life) {
  for (Bit &bit : fx.bits) {
    if (!count)
      return;
    if (bit.life > 0)
      continue;
    --count;
    const float angle = chance(360) * Rad, v = speed * (40 + chance(61)) * 0.01f;
    bit = {x, y, cosf(angle) * v, sinf(angle) * v, int16_t(life / 2 + chance(life)), uint8_t(size)};
  }
}

void ring(float x, float y, int radius, int life, bool filled) {
  Ring *oldest = fx.rings;
  for (Ring &r : fx.rings)
    if (r.life - r.age < oldest->life - oldest->age)
      oldest = &r;
  *oldest = {x, y, 0, int16_t(life), uint8_t(radius), filled};
}

void react(const Event &e) {
  const auto shake = [](float amount) { fx.shake = fmaxf(fx.shake, amount); };
  switch (e.type) {
    case Event::Fire:
      fx.muzzle = 45;
      fx.fired = true;
      shake(e.value == 4 || e.value == 1 ? 2 : 1);
      break;
    case Event::Beam:
      fx.beamMs = 130;
      fx.beamX = e.x, fx.beamY = e.y, fx.beamLength = e.value;
      burst(e.x, e.y + e.value, 6, 70, 1, 220);
      shake(3);
      break;
    case Event::Impact: burst(e.x, e.y, 3, 50, 1, 140); break;
    case Event::Ping:
      burst(e.x, e.y, 2, 80, 1, 120);
      ring(e.x, e.y, 4, 90, false);
      break;
    case Event::Kill:
    case Event::Stomp:
      burst(e.x, e.y, 9, 95, 1 + (e.type == Event::Stomp), 320);
      ring(e.x, e.y, 11, 130, false);
      fx.popMs = 260;
      fx.stomped |= e.type == Event::Stomp;
      shake(e.type == Event::Stomp ? 3 : 1.5f);
      break;
    case Event::Boom:
      ring(e.x, e.y, e.value, 170, true);
      burst(e.x, e.y, 8, 120, 2, 300);
      shake(4);
      break;
    case Event::Break: burst(e.x, e.y, 5, 70, 2, 330); break;
    case Event::Land:
    case Event::Jump:
      for (int side : {-1, 1})
        burst(e.x + side * 3, e.y - 1, 2, 35, 1, 180);
      break;
    case Event::Hurt:
      fx.invert = 90;
      burst(e.x, e.y, 10, 110, 1, 400);
      shake(6);
      break;
    case Event::Blocked:
      ring(e.x, e.y, 14, 220, false);
      shake(4);
      break;
    case Event::Empty: fx.empty = 260; break;
    case Event::GemTaken: burst(e.x, e.y, 2, 40, 1, 110); break;
    case Event::Healed:
      fx.banner = 900;
      fx.healed = true;
      break;
    case Event::ComboPaid:
      fx.banner = 900;
      fx.healed = false;
      fx.bannerValue = e.value;
      break;
    case Event::CoreHit:
      burst(e.x + chance(9) - 4, e.y, 4, 110, 1, 260);
      shake(2);
      break;
    case Event::Revived:
      fx.invert = 260;
      shake(7);
      break;
    case Event::Died:
      burst(e.x, e.y, 24, 120, 2, 700);
      ring(e.x, e.y, 30, 350, false);
      shake(8);
      break;
    case Event::Roar: shake(7); break;
  }
}

void stepEffects(uint32_t ms) {
  if (run.eventTotal - fx.seen > Game::EventCount)
    fx.seen = run.eventTotal - Game::EventCount;
  for (; fx.seen != run.eventTotal; ++fx.seen)
    react(run.events[fx.seen % Game::EventCount]);
  const float dt = ms * 0.001f;
  fx.shake = fmaxf(0, fx.shake - 26 * dt);
  for (int32_t *t : {&fx.invert, &fx.muzzle, &fx.beamMs, &fx.empty, &fx.banner, &fx.popMs})
    *t = max<int32_t>(0, *t - ms);
  for (Ring &r : fx.rings)
    if (r.age < r.life)
      r.age += ms;
  if (run.freezeMs > 0)
    return;
  for (Bit &bit : fx.bits) {
    if (bit.life <= 0)
      continue;
    bit.life -= ms;
    bit.vy += 160 * dt;
    bit.x += bit.vx * dt;
    bit.y += bit.vy * dt;
  }
  // Each piece of the scarf hangs on the one before it and trails in the wind.
  fx.scarfX[0] = run.x - run.facing;
  fx.scarfY[0] = run.y - 6;
  for (int i = 1; i < 5; ++i) {
    fx.scarfX[i] += (sinf(run.clockMs * 0.02f + i) * 14 - run.facing * 8) * dt;
    fx.scarfY[i] += 22 * dt;
    const float dx = fx.scarfX[i] - fx.scarfX[i - 1], dy = fx.scarfY[i] - fx.scarfY[i - 1];
    const float length = sqrtf(dx * dx + dy * dy);
    if (length > 3) {
      fx.scarfX[i] = fx.scarfX[i - 1] + dx * 3 / length;
      fx.scarfY[i] = fx.scarfY[i - 1] + dy * 3 / length;
    }
  }
}

// ---- Running the game ----

void open() {
  game.open();
  best = game.records.getUInt(BestKey);
  deepest = game.records.getUInt(LevelKey);
  wins = game.records.getUInt(WinsKey);
}

void close() { game.close(); }
void pause() { game.pause(); }
bool keepAwake() { return game.screen == TiltGame::Playing; }

Input readInput(const Buttons &buttons) {
  const ButtonInput &a = buttons[ButtonId::RightDown], &b = buttons[ButtonId::RightUp];
  const ButtonInput &left = buttons[ButtonId::LeftUp], &right = buttons[ButtonId::LeftDown];
  Input in = {};
  in.steer = game.tilt.x + right.held - left.held;
  in.fire = a.held || b.held;
  in.pressed = a.pressed || b.pressed;
  in.up = left.pressed;
  in.down = right.pressed;
  return in;
}

void save(const char *key, uint32_t &kept, uint32_t value) {
  if (value <= kept)
    return;
  kept = value;
  game.records.putUInt(key, value);
}

void update(const Buttons &buttons, uint32_t now) {
  const TiltGame::Screen before = game.screen;
  const TiltGame::Event event = game.update(buttons, now);
  if (game.screen != TiltGame::Playing)
    return;
  if (event == TiltGame::Start) {
    if (before == TiltGame::Result && run.phase == Game::Won)
      run.goDeeper();
    else
      run.start(esp_random());
    fx = {};
    fx.seen = run.eventTotal;
  }
  // The button that started or resumed play is not a move.
  run.step(before == TiltGame::Playing ? readInput(buttons) : Input{}, game.elapsedMs);
  stepEffects(game.elapsedMs);

  if (run.phase == Game::Over || run.phase == Game::Won) {
    game.finish(now, 900);
    record = run.score > best;
    save(BestKey, best, run.score);
    save(LevelKey, deepest, run.level + run.loop * (BossLevel + 1) + (run.phase == Game::Won));
    if (run.phase == Game::Won)
      save(WinsKey, wins, wins + 1);
  }
}

// ---- Pictures ----

constexpr char Standing[] =
    "..#####.."
    "..#####.."
    "..#o#o#.."
    "..#####.."
    "...###..."
    ".#######."
    ".#.###.#."
    "...#.#..."
    "..##.##.."
    ".###.###.";
constexpr char Running[] =
    "..#####.."
    "..#####.."
    "..##o#o.."
    "..#####.."
    "...###..."
    "..#####.#"
    "##.####.."
    "..##.##.."
    "###...##."
    "##....###";
constexpr char Diving[] =
    "#.#####.#"
    "#.#####.#"
    ".##o#o##."
    "..#####.."
    "...###..."
    "..#####.."
    "..#####.."
    "..#...#.."
    ".##...##."
    ".###.###.";
constexpr char Leaping[] =
    "..#####.."
    "..#####.."
    "..#o#o#.."
    "..#####.."
    "#..###..#"
    "#########"
    "...###..."
    "..##.##.."
    ".###.###."
    ".##...##.";
constexpr char GrubA[] =
    "...######.."
    ".#########."
    "#####o##o##"
    "#####o##o##"
    ".#########."
    ".##..#..##.";
constexpr char GrubB[] =
    "..######..."
    ".#########."
    "#####o##o##"
    "#####o##o##"
    ".#########."
    "..#.##.#...";
constexpr char BatUp[] =
    "#...........#"
    "##..#...#..##"
    "###.#####.###"
    ".####o#o####."
    "..#########.."
    "....#####...."
    "......#......";
constexpr char BatDown[] =
    "....#...#...."
    "....#####...."
    "..###o#o###.."
    ".###########."
    "###.#####.###"
    "##....#....##"
    "#...........#";
constexpr char ShellArt[] =
    "....#####...."
    "..##o###o##.."
    ".##o#####o##."
    ".#o#o###o#o#."
    "############."
    ".ooooooooo###"
    ".##.....##.##"
    ".##.....##...";
constexpr char PuffA[] =
    "...#####..."
    ".#########."
    "###########"
    "##oo###oo##"
    "##oo###oo##"
    "###########"
    "####ooo####"
    ".#########."
    "..#..#..#.."
    ".#..#..#...";
constexpr char PuffB[] =
    "..........."
    "..#######.."
    "###########"
    "##oo###oo##"
    "##oo###oo##"
    "####ooo####"
    "###########"
    "..#..#..#.."
    "..#..#..#.."
    "...#..#..#.";
constexpr char SpitterShut[] =
    "###......"
    "######..."
    "####oo##."
    "####oo###"
    "#########"
    "########."
    "######..."
    "###......";
constexpr char SpitterOpen[] =
    "###...##."
    "########."
    "####oo##."
    "####oo..."
    "#####...."
    "######..."
    "########."
    "###...##.";
constexpr char WaspA[] =
    "##..#...#..##"
    "###.#####.###"
    ".####o#o####."
    "..##.###.##.."
    "....#####...."
    "....ooooo...."
    "....#####...."
    "....ooooo...."
    ".....###....."
    "......#......";
constexpr char WaspB[] =
    "....#...#...."
    "....#####...."
    "#####o#o#####"
    "####.###.####"
    "....#####...."
    "....ooooo...."
    "....#####...."
    "....ooooo...."
    ".....###....."
    "......#......";
constexpr char GhostArt[] =
    "...#####..."
    ".##ooooo##."
    ".#ooooooo#."
    "#o##ooo##o#"
    "#o##ooo##o#"
    "#ooooooooo#"
    "#ooo###ooo#"
    "#oo#####oo#"
    "#ooo###ooo#"
    "#ooooooooo#"
    "#o#oo#oo#o#"
    ".#.##.##.#.";

struct Card { const char *name, *first, *second, *icon; }; // icons are 9 x 9
constexpr Card cards[PerkCount] = {
    {"SCATTER", "Fires 3", "at once",
     "...###..." "...###..." "....#...." "........." "#...#...#" "##..#..##" ".#..#..#." "#...#...#" "#...#...#"},
    {"LASER", "Burns all", "below you",
     ".#######." "..#####.." "...###..." "...###..." "...###..." "...###..." "...###..." "..#####.." "#.#.#.#.#"},
    {"RAPID", "Lots of", "quick fire",
     "...###..." "...###..." "........." "....#...." "...#....." "....#...." ".....#..." "....#...." "...#....."},
    {"ROCKETS", "Big blast,", "few shots",
     "..#...#.." "..##.##.." "..#####.." "..##o##.." "..##o##.." "..#####.." "..#####.." "...###..." "....#...."},
    {"HEART+", "One more", "and heal 2",
     ".##...##." "####.####" "#########" "####o####" "###ooo###" ".###o###." "..#####.." "...###..." "....#...."},
    {"AMMO+", "More shots", "per load",
     ".#..#..#." "###.#.###" "###.#.###" "###.#.###" "........." "###.#.###" "###.#.###" "###.#.###" "###.#.###"},
    {"MAGNET", "Gems fly", "to you",
     "ooo...ooo" "###...###" "###...###" "###...###" "###...###" "####.####" ".#######." "..#####.." "........."},
    {"SHIELD", "Stops one", "hit/level",
     "#########" "#ooo#ooo#" "#ooo#ooo#" "#ooo#ooo#" "#########" "#ooo#ooo#" ".#oo#oo#." "..#o#o#.." "...###..."},
    {"BOMBS", "Stomps", "explode",
     "......#.#" ".....#.#." "....#...#" "..####..." ".#oo####." ".#o#####." ".#######." ".#######." "..#####.."},
    {"DRONE", "It shoots", "with you",
     "##.....##" ".#######." "...###..." "..#o#o#.." "..#####.." "...###..." "....#...." "........." "....#...."},
    {"REBOUND", "Empty? One", "more jump",
     "....#...." "...###..." "..#####.." "....#...." "....#...." "........." "#.#.#.#.#" ".#.#.#.#." "#.#.#.#.#"},
    {"LEECH", "14 kills", "heal one",
     "....#...." "....#...." "...###..." "..##o##.." "..#####.." ".##o####." ".##o####." "..##o##.." "...###..."},
    {"SPARKS", "The dead", "throw fire",
     "#.......#" ".#.....#." "..#.#.#.." "...###..." "..#####.." "...###..." "..#.#.#.." ".#.....#." "#.......#"},
    {"IRON", "Stomp on", "anything",
     "..####..." "..####..." "..####..." "..#####.." "..#######" "..#######" "#########" "#.#.#.#.#" "........."},
    {"PHOENIX", "Come back", "just once",
     "#.......#" "##..#..##" "###.#.###" "#########" ".#######." "..#####.." "...###..." "..#.#.#.." ".#..#..#."},
};

constexpr const char *areaNames[Areas + 1] = {"OLD WELL", "CATACOMBS", "FURNACE", "THE NEST", "THE MAW"};

// Straight into the display's memory, which is turned a quarter: each byte is
// eight pixels across the upright screen. Much faster than drawing by rectangle.
uint8_t *frame;
int sway; // sideways shake
void lit(int x, int y) {
  x += sway;
  if (static_cast<unsigned>(x) < 64 && static_cast<unsigned>(y) < 128)
    frame[(63 - x) / 8 * 128 + y] |= 1 << ((63 - x) & 7);
}
void dark(int x, int y) {
  x += sway;
  if (static_cast<unsigned>(x) < 64 && static_cast<unsigned>(y) < 128)
    frame[(63 - x) / 8 * 128 + y] &= ~(1 << ((63 - x) & 7));
}
void across(int x, int y, int width) {
  while (width-- > 0)
    lit(x++, y);
}

// Text art with a dark edge, so that it stands out in front of anything.
void actor(int x, int y, int width, const char *art, bool flip = false, bool hollow = false) {
  for (int pass = 0; pass < 2; ++pass)
    for (int i = 0; art[i]; ++i) {
      if (art[i] == '.')
        continue;
      const int px = x + (flip ? width - 1 - i % width : i % width), py = y + i / width;
      if (!pass) {
        for (int dy = -1; dy <= 1; ++dy)
          for (int dx = -1; dx <= 1; ++dx)
            dark(px + dx, py + dy);
      } else if (art[i] == '#' && !(hollow && (px + py) % 2)) {
        lit(px, py);
      }
    }
}

void words(Adafruit_SSD1306 &d, int y, const char *text, int size = 1) {
  const int width = strlen(text) * 6 * size;
  d.setTextSize(size);
  d.setTextColor(Black);
  for (int dy = -1; dy <= 1; ++dy)
    for (int dx = -1; dx <= 1; ++dx) {
      d.setCursor((64 - width + size) / 2 + dx, y + dy);
      d.print(text);
    }
  d.setTextSize(1);
  d.setTextColor(White);
  Ui::centered(d, y, text, size);
}

// What the rock is filled with, so that each area looks different.
bool grain(int area, int x, int y) {
  switch (area) {
    case 0: return y % 4 == 0 ? x % 2 == 0 : (x + y / 4 * 4) % 8 == 0 && y % 2; // masonry
    case 1: return (x * 3 + y * 5) % 11 == 0;                                    // earth
    case 2: return (x + y) % 4 == 0;                                            // hot plates
    default: return (x % 6 - 3) * (x % 6 - 3) + (y % 6 - 3) * (y % 6 - 3) == 4; // comb
  }
}

void drawTile(Tile tile, int row, int column, int x, int y) {
  switch (tile) {
    case Tile::Rock: {
      const bool up = !solid(run.at(row - 1, column)), down = !solid(run.at(row + 1, column));
      const bool left = !solid(run.at(row, column - 1)), right = !solid(run.at(row, column + 1));
      for (int j = 0; j < Cell; ++j)
        for (int i = 0; i < Cell; ++i)
          if ((up && j < 2) || (down && j == 7) || (left && i == 0) || (right && i == 7) ||
              grain(run.area(), column * Cell + i, row * Cell + j))
            lit(x + i, y + j);
      break;
    }
    case Tile::Brick:
    case Tile::Ore:
      for (int j = 0; j < 7; ++j)
        for (int i = 0; i < 7; ++i)
          if (j != 3 && !(j < 3 ? i == 4 : i == 2))
            lit(x + i, y + j);
      if (tile == Tile::Ore)
        for (int i = -3; i <= 3; ++i)
          for (int j = -3; j <= 3; ++j)
            abs(i) + abs(j) < 3 ? lit(x + 3 + i, y + 3 + j) : abs(i) + abs(j) == 3 ? dark(x + 3 + i, y + 3 + j) : void();
      break;
    case Tile::Ledge:
      across(x, y, 8);
      across(x, y + 1, 8);
      lit(x + 1, y + 3), lit(x + 5, y + 3), lit(x + 3, y + 2), lit(x + 7, y + 2);
      break;
    case Tile::Crumble:
      for (int i = 0; i < 8; ++i)
        if (i != 3)
          lit(x + i, y), lit(x + i, y + 1 + (i * 5 + row) % 3);
      break;
    case Tile::Spikes:
      for (int i = 0; i < 8; ++i)
        for (int j = 7 - 3 * (2 - abs(i % 4 - 2)); j < 8; ++j)
          lit(x + i, y + j);
      break;
    case Tile::JetLeft:
    case Tile::JetRight: {
      const int side = tile == Tile::JetLeft ? 1 : -1, from = side > 0 ? Left : Right - 1;
      const int state = run.jet(row);
      for (int j = 1; j < 7; ++j)
        across(side > 0 ? from : from - 2, y + j, j == 3 || j == 4 ? 1 : 3);
      const int reach = state == 2 ? 3 * Cell : state ? 6 : 0;
      for (int i = 3; i < reach; ++i) {
        const int half = state == 1 ? chance(2) : 1 + (i > 6) + (i > 13) - 2 * (i > 21) + chance(2);
        for (int j = -half; j <= half; ++j)
          if (state == 1 || (i + chance(3)) % 4)
            lit(from + side * i, y + 4 + j);
      }
      break;
    }
    default: break;
  }
}

void drawWell(int camera) {
  const int first = floorf(float(camera) / Cell);
  const int area = run.area();
  for (int y = 0; y < 128; ++y) { // the two walls
    const int world = y + camera;
    if (world < 0 && run.level != BossLevel)
      continue;
    lit(Left - 1, y);
    lit(Right, y);
    for (int i = 0; i < Left - 1; ++i) {
      if (grain(area, i + 5, world + 64))
        lit(i, y);
      if (grain(area, i, world + 67))
        lit(63 - i, y);
    }
  }
  for (int row = first; row <= first + 16; ++row)
    for (int column = 0; column < Columns; ++column) {
      const Tile tile = run.at(row, column);
      if (tile != Tile::Empty)
        drawTile(tile, row, column, Left + column * Cell, row * Cell - camera);
    }
}

void drawGem(int x, int y) {
  static const uint8_t half[4] = {0, 1, 2, 1};
  const int turn = half[(run.clockMs / 90 + x) % 4]; // spins
  for (int j = -2; j <= 2; ++j) {
    const int w = min(turn, 2 - abs(j));
    for (int i = -w; i <= w; ++i)
      lit(x + i, y + j);
  }
}

void drawFoe(const Foe &foe, int camera) {
  const int x = lroundf(foe.x), y = lroundf(foe.y) - camera;
  const bool flip = foe.side < 0, beat = foe.timer / 110 % 2, hollow = foe.flash;
  switch (foe.kind) {
    case Kind::Grub: actor(x - 5, y - 3, 11, foe.timer / 160 % 2 ? GrubA : GrubB, flip, hollow); break;
    case Kind::Bat: actor(x - 6, y - 3, 13, foe.mode && beat ? BatUp : BatDown, flip, hollow); break;
    case Kind::Shell: actor(x - 6, y - 4, 13, ShellArt, flip, hollow); break;
    case Kind::Puff: actor(x - 5, y - 5, 11, foe.timer / 260 % 2 ? PuffA : PuffB, flip, hollow); break;
    case Kind::Spitter:
      actor(x - 4, y - 4, 9, foe.timer > 1500 || foe.timer < 200 ? SpitterOpen : SpitterShut,
            flip, hollow);
      break;
    case Kind::Wasp: {
      const int shiver = foe.mode == 1 ? foe.timer / 40 % 2 * 2 - 1 : 0;
      actor(x - 6 + shiver, y - 5, 13, foe.timer / 45 % 2 ? WaspA : WaspB, flip, hollow);
      break;
    }
    case Kind::Ghost: actor(x - 5, y - 6 + beat, 11, GhostArt); break;
    case Kind::Urchin: { // hollow and spinning: do not step on it
      for (int j = -5; j <= 5; ++j)
        for (int i = -5; i <= 5; ++i) {
          const int r = i * i + j * j;
          if (r < 26)
            dark(x + i, y + j);
          if (hollow ? r < 16 : r >= 9 && r < 16)
            lit(x + i, y + j);
        }
      for (int i = 0; i < 8; ++i) {
        const float a = i * 0.7854f + foe.timer * 0.0016f, s = sinf(a), c = cosf(a);
        for (float r = 4; r < 7; r += 0.7f)
          lit(lroundf(x + c * r), lroundf(y + s * r));
      }
      lit(x + flip, y), lit(x + flip - 1, y);
      break;
    }
    default: break;
  }
}

void drawShot(const Shot &shot, int camera) {
  const int x = lroundf(shot.x), y = lroundf(shot.y) - camera;
  switch (shot.type) {
    case Shot::Bullet:
    case Shot::Helper:
      for (int j = -3; j <= 1; ++j)
        across(x - (j > -3), y + j, j > -3 ? 3 : 1);
      break;
    case Shot::Rocket:
      for (int j = -4; j <= 2; ++j)
        across(x - (j < 1 ? 2 : 1), y + j, j < 1 ? 5 : 3);
      dark(x, y - 1);
      lit(x + chance(3) - 1, y - 6), lit(x + chance(5) - 2, y - 8);
      break;
    case Shot::Spark: across(x, y, 2), across(x, y + 1, 2); break;
    case Shot::Spit: // blinks, unlike anything harmless
      for (int j = -3; j <= 3; ++j)
        for (int i = -3; i <= 3; ++i) {
          const int r = i * i + j * j;
          if (r < 12)
            r < 9 && (r > 3 || millis() / 60 % 2) ? lit(x + i, y + j) : dark(x + i, y + j);
        }
      break;
    case Shot::Spine:
      for (int j = 0; j < 12; ++j)
        across(x - (j > 4), y + j, j > 4 ? 3 : 1);
      break;
  }
}

void drawPlayer(int camera) {
  const int x = lroundf(run.x), y = lroundf(run.y) - camera;
  if (run.safeMs > 0 && run.levelMs > 900 && run.safeMs / 70 % 2 && run.freezeMs <= 0)
    return;
  for (int i = 4; i > 0; --i) // the scarf, two pixels thick
    for (float part = 0; part < 1; part += 0.34f) {
      const int sx = lroundf(fx.scarfX[i] + (fx.scarfX[i - 1] - fx.scarfX[i]) * part);
      const int sy = lroundf(fx.scarfY[i] + (fx.scarfY[i - 1] - fx.scarfY[i]) * part) - camera;
      lit(sx, sy), lit(sx + 1, sy), lit(sx, sy + 1), lit(sx + 1, sy + 1);
    }
  const char *pose = !run.grounded ? (run.vy > 45 ? Diving : Leaping)
      : fabsf(run.vx) > 14 && run.clockMs / 80 % 2 ? Running : Standing;
  actor(x - 4, y - 10, 9, pose, run.facing < 0);
  if (fx.muzzle && run.phase == Game::Falling) {
    for (int j = 0; j < 5; ++j)
      across(x - (4 - j), y + 1 + j, 9 - 2 * j);
  }
  if (run.shield)
    for (int a = 0; a < 360; a += 20)
      if ((a / 20 + run.clockMs / 80) % 3)
        lit(lroundf(x + 9 * cosf(a * Rad)), lroundf(y - 5 + 9 * sinf(a * Rad)));

  // Shots left, right above the head where the eyes already are.
  const int most = run.maxAmmo(), width = most > 12 ? 13 : most * 2 - 1;
  const int left = most > 12 ? (run.ammo * width + most - 1) / most : run.ammo * 2 - 1;
  if (!run.grounded || run.ammo < most) {
    const bool flicker = fx.empty && fx.empty / 50 % 2;
    for (int i = -1; i <= width; ++i)
      for (int j = 0; j < 4; ++j)
        dark(x - width / 2 + i, y - 16 + j);
    for (int i = 0; i < width; ++i)
      if (flicker || (i < left && (most > 12 || i % 2 == 0)))
        lit(x - width / 2 + i, y - 15), lit(x - width / 2 + i, y - 14);
  }
  if (run.has(Perk::Drone)) {
    const int dx = lroundf(run.droneX), dy = lroundf(run.droneY) - camera;
    const int wing = run.clockMs / 50 % 2;
    across(dx - 1, dy, 3), across(dx - 1, dy + 1, 3);
    lit(dx - 3, dy - wing), lit(dx - 2, dy - wing), lit(dx + 2, dy - wing), lit(dx + 3, dy - wing);
  }
}

void drawBoss(int camera) {
  const Boss &b = run.boss;
  const int top = lroundf(run.bossTop()) - camera;
  const float open = b.jaws;
  // The eye in its throat, looking up at the player.
  if (open > 0.15f) {
    const int cy = top + 12, look = lroundf(fmaxf(-2, fminf(2, (run.x - 32) * 0.12f)));
    for (int j = -7; j <= 7; ++j)
      for (int i = -7; i <= 7; ++i) {
        const int r = i * i + j * j, p = (i - look) * (i - look) + (j + 2) * (j + 2);
        if (r < 52 && (b.flash ? r > 36 : p > 6 || p < 2))
          lit(32 + i, cy + j);
      }
  }
  for (int y = top + 30; y < 128; ++y) // the neck, once it comes up
    for (int i = -21; i <= 21; ++i) {
      const int ring = (y - top) % 9, wide = 21 - (ring == 0 || ring == 8 ? 3 : ring == 1 || ring == 7 ? 1 : 0);
      if (abs(i) <= wide && ring && (abs(i) > 8 || ring > 2))
        lit(32 + i, y);
      else
        dark(32 + i, y);
    }
  for (int j = -4; j < 34; ++j) { // two halves of a dome that swing apart
    const int y = top + j;
    if (y > 127)
      break;
    const float down = fminf(1, fmaxf(0, (j + 4 * open) / 26.0f)), left = 1 - down;
    if (j < 0 && open < 0.3f)
      continue;
    const float outer = 27 * sqrtf(1 - left * left) * (1 - 0.35f * open * left) + open * 9 * left;
    const int tooth = abs((j + 40) % 6 - 3);
    const float inner = open * 18 * sqrtf(left) + (open > 0.2f ? 1 - tooth : (tooth - 1) * 1.2f);
    for (int side = -1; side <= 1; side += 2)
      for (int i = 0; i < 30; ++i) {
        const float in = open > 0.2f ? inner : side * inner;
        if (i > outer + 1 || i < in - (open > 0.2f ? 2 : 0))
          continue;
        const int x = 32 + side * i;
        const bool edge = i > outer - 1 || i < in + (open > 0.2f ? 3 : 1);
        const bool scale = j % 6 == 5 && i > outer - 11; // ribs along the back
        const bool brow = j > 9 && j < 15 && i > 14 && i < 21 && j - 9 > (i - 14) / 2 + 1; // small eyes
        if (b.flash && !edge ? (i + j) % 2 : i < in + (open > 0.2f ? 0 : 1) ? false : edge || (!scale && !brow))
          lit(x, y);
        else
          dark(x, y);
      }
  }
  if (b.state == Boss::Warn && b.timer / 70 % 2)
    for (int i = 0; i < 4; ++i)
      if (b.lanes & (1 << i))
        for (int y = 14; y < top - 2; y += 6)
          for (int j = 0; j < 3; ++j)
            across(Left + 6 + i * 14 - 2 + j, y - j, 1), across(Left + 6 + i * 14 + 2 - j, y - j, 1);
}

void drawEffects(int camera) {
  for (const Bit &bit : fx.bits) {
    if (bit.life <= 0)
      continue;
    const int x = lroundf(bit.x), y = lroundf(bit.y) - camera;
    const int size = bit.life > 120 ? bit.size : 1;
    for (int j = 0; j < size; ++j)
      across(x, y + j, size);
  }
  for (const Ring &r : fx.rings) {
    if (r.age >= r.life)
      continue;
    const float part = float(r.age) / r.life, outer = r.radius * sqrtf(part);
    const float inner = r.filled ? r.radius * (part * 1.6f - 0.6f) : outer - 1.6f * (1.3f - part);
    const int cx = lroundf(r.x), cy = lroundf(r.y) - camera, reach = ceilf(outer);
    for (int j = -reach; j <= reach; ++j)
      for (int i = -reach; i <= reach; ++i) {
        const int d = i * i + j * j;
        if (d <= outer * outer && (inner <= 0 || d >= inner * inner))
          lit(cx + i, cy + j);
      }
  }
  if (fx.beamMs) {
    const int half = fx.beamMs / 40;
    for (int j = 0; j < fx.beamLength; ++j)
      across(fx.beamX - half - (j % 5 == 0), fx.beamY + j - camera, 2 * half + 1 + 2 * (j % 5 == 0));
  }
}

void heart(int x, int y, bool full) {
  static constexpr char shape[] = ".#.#.######.#.#.###...#..";
  static constexpr char husk[] = ".#.#.#.#.##...#.#.#...#..";
  for (int i = 0; i < 25; ++i)
    if ((full ? shape : husk)[i] == '#')
      lit(x + i % 5, y + i / 5);
}

void drawStatus(Adafruit_SSD1306 &d) {
  for (int y = 0; y < 9; ++y)
    for (int x = 0; x < 64; ++x)
      dark(x, y);
  for (int i = 0; i < run.maxHearts; ++i)
    heart(1 + i * 6, 0, i < run.hearts);
  char text[8];
  snprintf(text, sizeof(text), "%lu", static_cast<unsigned long>(run.score));
  Ui::tiny(d, 64 - 4 * strlen(text), 0, text);
  if (run.boss.state != Boss::Away) {
    for (int y : {6, 8})
      across(0, y, 64);
    across(0, 7, 64 * max(0, run.boss.hp) / run.boss.maxHp);
  } else { // gems toward the next heart
    across(0, 7, 64 * run.bank / Game::GemsPerHeart);
  }
}

void drawLessons(Adafruit_SSD1306 &d) {
  if (deepest || run.level || run.loop || run.phase != Game::Falling)
    return;
  // It covers the way ahead, so nothing stays for long.
  const bool steer = run.levelMs < 2800;
  const bool shoot = !steer && !fx.fired && run.levelMs < 9000;
  if (!steer && !shoot && (fx.stomped || run.levelMs > 13000))
    return;
  d.fillRect(0, 105, 64, 23, Black);
  d.drawFastHLine(0, 105, 64, White);
  if (steer) {
    Ui::centered(d, 108, "TILT TO");
    Ui::centered(d, 118, "STEER");
  } else if (shoot) {
    Ui::hint(d, 108, ButtonId::RightDown, "IN AIR:");
    Ui::centered(d, 118, "HOLD FIRE");
  } else {
    Ui::centered(d, 108, "LAND ON");
    Ui::centered(d, 118, "MONSTERS");
  }
}

void label(char *text, int size, int level, int loop) {
  if (level >= BossLevel)
    snprintf(text, size, "BOSS");
  else
    snprintf(text, size, "%d-%d%s", level / LevelsPerArea + 1, level % LevelsPerArea + 1, loop ? "+" : "");
}

void drawFall(Adafruit_SSD1306 &d) {
  int camera = lroundf(run.camera);
  if (fx.shake > 0.5f) {
    const int reach = lroundf(fx.shake);
    camera += chance(2 * reach + 1) - reach;
    sway = chance(reach + 1) - reach / 2;
  }
  // Streaks of air show the speed where the well is empty.
  if (run.vy > 70 || run.boss.state != Boss::Away)
    for (int i = 0; i < 7; ++i) {
      const int x = Left + 4 + (i * 37 + 11) % 49;
      const int y = 127 - (run.clockMs / 4 * (3 + i % 3) / 3 + i * 53) % 150;
      for (int j = 0; j < 7; j += 2)
        lit(x, y + j);
    }
  drawWell(camera);
  for (const Gem &gem : run.gems)
    if (gem.on && (!gem.loose || gem.life > 900 || gem.life / 80 % 2))
      drawGem(lroundf(gem.x), lroundf(gem.y) - camera);
  if (run.boss.state != Boss::Away)
    drawBoss(camera);
  for (const Foe &foe : run.foes)
    if (foe.on)
      drawFoe(foe, camera);
  if (run.phase == Game::Falling || run.phase == Game::Won)
    drawPlayer(camera);
  else if (run.phase == Game::Dying)
    actor(lroundf(run.x) - 4, lroundf(run.y) - 10 - camera, 9, Diving, run.phaseMs / 90 % 2);
  for (const Shot &shot : run.shots)
    if (shot.on)
      drawShot(shot, camera);
  drawEffects(camera);
  sway = 0;

  char text[12];
  if (run.combo > 1 && run.phase == Game::Falling) {
    snprintf(text, sizeof(text), "x%d", run.combo);
    if (run.boss.state == Boss::Away) {
      words(d, 12, text, fx.popMs ? 2 : 1);
    } else { // the player fights right up here
      d.setCursor(run.x < 32 ? 58 - 6 * strlen(text) : 6, 12);
      d.print(text);
    }
  }
  if (run.levelMs < 1200 && run.phase == Game::Falling) {
    label(text, sizeof(text), run.level, run.loop);
    words(d, 58, text, 2);
    words(d, 77, areaNames[run.area()]);
  } else if (fx.banner && run.combo < 2 && run.phase == Game::Falling) {
    if (fx.healed)
      snprintf(text, sizeof(text), "+1 HEART");
    else
      snprintf(text, sizeof(text), "COMBO %d", fx.bannerValue);
    if (fx.banner > 300 || fx.banner / 60 % 2)
      words(d, 26, text);
  }
  drawStatus(d);
  drawLessons(d);
  if (fx.invert)
    for (int i = 0; i < 1024; ++i)
      frame[i] ^= 0xFF;
}

void drawChoice(Adafruit_SSD1306 &d) {
  char text[12];
  if (run.level >= 0) {
    label(text, sizeof(text), run.level, run.loop);
    strcat(text, " DONE");
  } else {
    strcpy(text, "DEEPER!");
  }
  d.fillRect(0, 0, 64, 11, White);
  d.setTextColor(Black);
  Ui::centered(d, 2, text);
  d.setTextColor(White);
  for (int i = 0; i < 3; ++i) { // the cards slide in one after another
    const Card &card = cards[static_cast<int>(run.offers[i])];
    const int late = int(run.phaseMs) - i * 90;
    const int slide = late < 160 ? 64 - max(0, late) * 64 / 160 : 0;
    const int y = 16 + i * 23;
    const bool chosen = i == run.choice;
    if (chosen)
      d.fillRoundRect(slide, y, 64, 20, 3, White);
    else
      d.drawRoundRect(slide, y, 64, 20, 3, White);
    const int ink = chosen ? Black : White;
    for (int j = 0; j < 81; ++j)
      if (card.icon[j] == '#')
        d.drawPixel(slide + 5 + j % 9, y + 5 + j / 9, ink);
    d.setTextColor(ink);
    d.setCursor(slide + 18, y + 6);
    d.print(card.name);
    d.setTextColor(White);
  }
  const Card &card = cards[static_cast<int>(run.offers[run.choice])];
  Ui::centered(d, 88, card.first);
  Ui::centered(d, 98, card.second);
  Ui::prompt(d, "TAKE");
}

void drawResult(Adafruit_SSD1306 &d) {
  const bool won = run.phase == Game::Won;
  char text[12];
  Ui::title(d, won ? "YOU WON!" : record ? "NEW BEST!" : "SPLAT!");
  if (won) {
    Ui::centered(d, 17, "The Maw is");
    Ui::centered(d, 27, "dead.");
  } else {
    label(text, sizeof(text), run.level, run.loop);
    Ui::centered(d, 19, text, 2);
  }
  Ui::centered(d, 42, run.score, run.score < 100000 ? 2 : 1);
  snprintf(text, sizeof(text), "Kills %d", run.kills);
  Ui::centered(d, 62, text);
  snprintf(text, sizeof(text), "Combo %d", run.bestCombo);
  Ui::centered(d, 72, text);
  Ui::best(d, 84, best);
  Ui::hint(d, 98, ButtonId::RightUp, "Title");
  Ui::prompt(d, won ? "DEEPER" : "RETRY");
}

void drawTitle(Adafruit_SSD1306 &d) {
  const uint32_t t = millis();
  for (int i = 0; i < 9; ++i) { // falling past the title
    const int x = 2 + i * 7 + i % 2 * 2, y = 36 - (t / (9 + i % 4 * 3) + i * 23) % 44;
    for (int j = 0; j < 6; ++j)
      if (y + j < 34)
        lit(x, y + j);
  }
  const int bob = lroundf(2 * sinf(t * 0.004f));
  d.fillRect(20, 3 + bob, 24, 24, Black);
  Ui::sprite(d, 23, 6 + bob, 9, Diving, 2);
  for (int i = 0; i < 5; ++i)
    d.fillRect(20 - i * 2, 12 + bob - i * 2 + lroundf(sinf(t * 0.02f + i)), 3, 3, White);
  words(d, 35, "FREEFALL");
  Ui::best(d, 48, best);
  if (wins)
    Ui::sprite(d, 1, 34, 9, cards[static_cast<int>(Perk::Phoenix)].icon);
}

void draw(Adafruit_SSD1306 &d) {
  frame = d.getBuffer();
  if (game.screen == TiltGame::Playing) {
    if (run.phase == Game::Choosing)
      drawChoice(d);
    else
      drawFall(d);
  } else if (game.screen == TiltGame::Result) {
    drawResult(d);
  } else {
    if (game.screen == TiltGame::Title)
      drawTitle(d);
    game.drawControls(d);
    Ui::hint(d, 91, ButtonId::RightDown, "Fire");
  }
}
}

extern const App freefallApp = {"Freefall", Icons::Freefall, open, update, draw,
                                close, pause, nullptr, keepAwake};
