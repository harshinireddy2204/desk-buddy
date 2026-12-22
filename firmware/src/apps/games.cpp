#include "apps/games.h"

#include <Arduino.h>

#include "apps/apps.h"
#include "audio/audio.h"
#include "face/eyes.h"
#include "hal/display.h"

namespace {

// --- Games menu ------------------------------------------------------------------------

struct GameTile { int16_t x, y; const char* label; const char* sub; Screen target; uint16_t color; };
const GameTile GAME_TILES[] = {{150, 175, "Dice", "shake!", Screen::DICE, WHITE},
                               {316, 175, "XO", "vs Zoro", Screen::XO, CYAN},
                               {150, 320, "RPS", "rock...", Screen::RPS, ORANGE},
                               {316, 320, "Quick", "reflex", Screen::QUICK, GREEN}};

void drawMenu(uint32_t) {
  gfx->fillScreen(BLACK);
  display::text("GAMES", 233, 70, 3, GREEN);
  for (const GameTile& t : GAME_TILES) {
    gfx->fillCircle(t.x, t.y, 62, PANEL);
    gfx->drawCircle(t.x, t.y, 62, t.color);
    display::text(t.label, t.x, t.y - 10, 3, t.color);
    display::text(t.sub, t.x, t.y + 22, 2, GREY);
  }
}

void menuInput(Gesture g, int16_t x, int16_t y) {
  if (g != Gesture::TAP) return;
  for (const GameTile& t : GAME_TILES)
    if (display::inCircle(x, y, t.x, t.y, 64)) apps::go(t.target);
}

// Small helpers used by the games
void winSound(int result) {   // 1 you win, 2 Zoro wins, 3 draw
  audio::sfx(result == 1 ? audio::Sfx::SURPRISED : result == 2 ? audio::Sfx::HAPPY : audio::Sfx::DONE);
}

// --- Dice: the number flips faster, then slower, then stops ---------------------------

uint8_t dice_value = 1, dice_forced = 0;
uint32_t roll_until = 0, next_flip = 0;

void drawDice(uint32_t now) {
  gfx->fillScreen(BLACK);
  int16_t jx = 0, jy = 0;
  if (roll_until && now < roll_until) {
    if (now >= next_flip) {
      dice_value = 1 + (dice_value + esp_random() % 5) % 6;   // always a different face
      next_flip = now + 70 + (900 - (roll_until - now)) / 6;  // slows down
    }
    jx = esp_random() % 21 - 10;                              // jiggle
    jy = esp_random() % 21 - 10;
  } else if (roll_until) {
    roll_until = 0;
    if (dice_forced) dice_value = dice_forced;
    audio::sfx(audio::Sfx::CHIME);
  }
  const int16_t x0 = 233 - 115 + jx, y0 = 233 - 115 + jy, h = 115, o = 62;
  gfx->fillRoundRect(x0, y0, 230, 230, 36, WHITE);
  auto pip = [&](int dx, int dy) { gfx->fillCircle(x0 + h + dx, y0 + h + dy, 22, eyes::color()); };
  const uint8_t v = dice_value;
  if (v % 2) pip(0, 0);
  if (v >= 2) { pip(-o, -o); pip(o, o); }
  if (v >= 4) { pip(o, -o); pip(-o, o); }
  if (v == 6) { pip(-o, 0); pip(o, 0); }
  if (!roll_until) display::text("tap or shake", 233, 420, 2, GREY);
}

void diceInput(Gesture g, int16_t, int16_t) { if (g == Gesture::TAP) games::rollDice(); }

// --- XO: you are X, Zoro is O ------------------------------------------------------------

int8_t board[9];                 // 0 empty, 1 you, 2 Zoro
uint8_t xo_result = 0;           // 0 playing, 1 you won, 2 Zoro won, 3 draw
uint32_t zoro_moves_at = 0;      // Zoro "thinks" for 0.6 s
uint16_t score_you = 0, score_zoro = 0;
const uint8_t LINES[8][3] = {{0,1,2},{3,4,5},{6,7,8},{0,3,6},{1,4,7},{2,5,8},{0,4,8},{2,4,6}};

int8_t winner() {
  for (auto& l : LINES)
    if (board[l[0]] && board[l[0]] == board[l[1]] && board[l[1]] == board[l[2]]) return board[l[0]];
  for (int8_t cell : board) if (!cell) return 0;
  return 3;
}

int completesLine(int8_t who) {  // empty cell that gives `who` three in a row
  for (auto& l : LINES) {
    int mine = 0, empty = -1;
    for (int k : l) {
      if (board[k] == who) mine++;
      else if (!board[k]) empty = k;
    }
    if (mine == 2 && empty >= 0) return empty;
  }
  return -1;
}

// Win if possible, else block you, else (sometimes a random move, so you can
// win) centre, a corner, anything.
void zoroMove() {
  int m = completesLine(2);
  if (m < 0) m = completesLine(1);
  int free[9], n = 0;
  for (int i = 0; i < 9; i++) if (!board[i]) free[n++] = i;
  if (m < 0 && esp_random() % 100 < 15) m = free[esp_random() % n];
  if (m < 0 && !board[4]) m = 4;
  static const int CORNERS[4] = {0, 2, 6, 8};
  for (int k = 0, s = esp_random() % 4; m < 0 && k < 4; k++)
    if (!board[CORNERS[(s + k) % 4]]) m = CORNERS[(s + k) % 4];
  if (m < 0) m = free[0];
  board[m] = 2;
}

void finishIfOver() {
  xo_result = winner();
  if (xo_result == 1) score_you++;
  if (xo_result == 2) score_zoro++;
  if (xo_result) winSound(xo_result);
}

void openXo() { memset(board, 0, sizeof(board)); xo_result = 0; zoro_moves_at = 0; }

void drawXo(uint32_t now) {
  if (!xo_result && zoro_moves_at && now >= zoro_moves_at) { zoro_moves_at = 0; zoroMove(); finishIfOver(); }
  gfx->fillScreen(BLACK);
  char b[32];
  static const char* RESULT[] = {"", "You win! Tap", "Zoro wins! Tap", "Draw! Tap"};
  if (xo_result) strcpy(b, RESULT[xo_result]);
  else if (zoro_moves_at) strcpy(b, "Zoro is thinking");
  else snprintf(b, sizeof(b), "You %u - %u Zoro", score_you, score_zoro);
  display::text(b, 233, 62, 2, WHITE);
  constexpr int16_t X0 = 83, Y0 = 93, CELL = 100;
  for (int i = 1; i < 3; i++) {
    gfx->fillRect(X0 + i * CELL - 2, Y0 + 6, 4, 3 * CELL - 12, DARK);
    gfx->fillRect(X0 + 6, Y0 + i * CELL - 2, 3 * CELL - 12, 4, DARK);
  }
  for (int i = 0; i < 9; i++) {
    const int16_t cx = X0 + i % 3 * CELL + CELL / 2, cy = Y0 + i / 3 * CELL + CELL / 2;
    if (board[i] == 1) {
      for (int d = -3; d <= 3; d++) {
        gfx->drawLine(cx - 28 + d, cy - 28, cx + 28 + d, cy + 28, eyes::color());
        gfx->drawLine(cx + 28 + d, cy - 28, cx - 28 + d, cy + 28, eyes::color());
      }
    } else if (board[i] == 2) {
      gfx->fillCircle(cx, cy, 32, WHITE);
      gfx->fillCircle(cx, cy, 24, BLACK);
    }
  }
}

void xoInput(Gesture g, int16_t x, int16_t y) {
  if (g != Gesture::TAP) return;
  if (xo_result) { openXo(); return; }
  const int col = (x - 83) / 100, row = (y - 93) / 100;
  if (zoro_moves_at || x < 83 || y < 93 || col > 2 || row > 2 || board[row * 3 + col]) return;
  board[row * 3 + col] = 1;
  finishIfOver();
  if (!xo_result) zoro_moves_at = millis() + 600;
}

// --- Rock Paper Scissors ---------------------------------------------------------------------

const char* RPS_NAMES[3] = {"Rock", "Paper", "Scissors"};
int8_t rps_you = -1, rps_zoro = -1;
uint16_t rps_score_you = 0, rps_score_zoro = 0;

void openRps() { rps_you = rps_zoro = -1; }

void drawRps(uint32_t) {
  gfx->fillScreen(BLACK);
  char b[40];
  snprintf(b, sizeof(b), "You %u - %u Zoro", rps_score_you, rps_score_zoro);
  display::text(b, 233, 80, 2, GREY);
  if (rps_you < 0) {
    display::text("Pick one!", 233, 190, 4, WHITE);
  } else {
    snprintf(b, sizeof(b), "You: %s", RPS_NAMES[rps_you]);
    display::text(b, 233, 140, 3, eyes::color());
    snprintf(b, sizeof(b), "Zoro: %s", RPS_NAMES[rps_zoro]);
    display::text(b, 233, 185, 3, WHITE);
    const int r = (rps_you - rps_zoro + 3) % 3;   // 0 tie, 1 you win, 2 Zoro wins
    display::text(r == 0 ? "Tie!" : r == 1 ? "You win!" : "Zoro wins!", 233, 245, 4, r == 0 ? LIGHT : r == 1 ? GREEN : ORANGE);
  }
  for (int i = 0; i < 3; i++) display::pill(123 + i * 110, 340, 104, 60, RPS_NAMES[i], BUTTON, WHITE);
}

void rpsInput(Gesture g, int16_t x, int16_t y) {
  if (g != Gesture::TAP) return;
  for (int i = 0; i < 3; i++) {
    if (!display::inBox(x, y, 123 + i * 110, 340, 108, 70)) continue;
    rps_you = i;
    rps_zoro = esp_random() % 3;
    const int r = (rps_you - rps_zoro + 3) % 3;
    if (r == 1) rps_score_you++;
    if (r == 2) rps_score_zoro++;
    winSound(r == 0 ? 3 : r);
  }
}

// --- Quick: wait for green, then tap as fast as you can ------------------------------------
// Uses the moment the finger touches down (not a finished tap) for accuracy.

enum class Quick : uint8_t { READY, WAIT, GO, RESULT, TOO_SOON } quick = Quick::READY;
uint32_t go_at = 0, reaction_ms = 0, best_ms = 0;

void openQuick() { quick = Quick::READY; }

void drawQuick(uint32_t now) {
  static bool was_down = false;
  const bool pressed = touch::held() && !was_down;
  was_down = touch::held();
  if (quick == Quick::WAIT && now >= go_at) { quick = Quick::GO; audio::sfx(audio::Sfx::LISTEN); }
  if (pressed) {
    if (quick == Quick::WAIT) { quick = Quick::TOO_SOON; audio::sfx(audio::Sfx::SAD); }
    else if (quick == Quick::GO) {
      reaction_ms = now - go_at;
      if (!best_ms || reaction_ms < best_ms) best_ms = reaction_ms;
      quick = Quick::RESULT;
      audio::sfx(reaction_ms < 300 ? audio::Sfx::LOVE : audio::Sfx::HAPPY);
    } else {
      quick = Quick::WAIT;
      go_at = now + 1500 + esp_random() % 3000;
    }
  }
  char b[32];
  switch (quick) {
    case Quick::READY:
      gfx->fillScreen(BLACK);
      display::text("QUICK!", 233, 150, 5, GREEN);
      display::caption("Tap to start. When the screen turns GREEN, tap as fast as you can.", 230, WHITE);
      break;
    case Quick::WAIT:
      gfx->fillScreen(0xA000);
      display::text("Wait...", 233, 220, 5, WHITE);
      break;
    case Quick::GO:
      gfx->fillScreen(GREEN);
      display::text("TAP!", 233, 220, 8, BLACK);
      break;
    case Quick::RESULT:
      gfx->fillScreen(BLACK);
      snprintf(b, sizeof(b), "%lu ms", (unsigned long)reaction_ms);
      display::text(b, 233, 190, 6, WHITE);
      snprintf(b, sizeof(b), "Best: %lu ms", (unsigned long)best_ms);
      display::text(b, 233, 270, 3, GREEN);
      display::text("tap to play again", 233, 340, 2, GREY);
      break;
    case Quick::TOO_SOON:
      gfx->fillScreen(BLACK);
      display::text("Too soon!", 233, 200, 5, ORANGE);
      display::text("tap to try again", 233, 290, 2, GREY);
      break;
  }
}

void quickInput(Gesture, int16_t, int16_t) {}   // handled in drawQuick (touch-down)

}  // namespace

namespace games {

void rollDice(uint8_t result) {
  dice_forced = result;
  roll_until = millis() + 900;
  next_flip = 0;
  apps::go(Screen::DICE);
}

}  // namespace games

const App gamesApp = {drawMenu, menuInput, Screen::LAUNCHER};
const App diceApp  = {drawDice, diceInput, Screen::GAMES};
const App xoApp    = {drawXo, xoInput, Screen::GAMES, openXo};
const App rpsApp   = {drawRps, rpsInput, Screen::GAMES, openRps};
const App quickApp = {drawQuick, quickInput, Screen::GAMES, openQuick};
