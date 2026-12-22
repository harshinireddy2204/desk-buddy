#include "apps/apps.h"

#include "hal/display.h"

namespace {

// Same order as the Screen enum.
const App* const SCREENS[] = {&faceApp,  &launcherApp, &talkApp, &clockApp, &timerApp, &alarmApp, &gamesApp,
                              &diceApp,  &xoApp,       &rpsApp,  &quickApp, &tunesApp, &wifiApp,  &settingsApp};
static_assert(sizeof(SCREENS) / sizeof(SCREENS[0]) == (int)Screen::COUNT, "one App per Screen");

Screen screen = Screen::FACE;

}  // namespace

namespace apps {

void go(Screen s) {
  screen = s;
  if (SCREENS[(int)s]->open) SCREENS[(int)s]->open();
}

Screen current() { return screen; }

void draw(uint32_t now) { SCREENS[(int)screen]->draw(now); }

void input(Gesture g) {
  const App* app = SCREENS[(int)screen];
  if (screen != Screen::FACE && touch::isSwipeSide(g)) go(app->back);
  else app->input(g, touch::x(), touch::y());
}

}  // namespace apps

// --- Launcher: the grid of app buttons ----------------------------------------------

namespace {

struct Tile { int16_t x, y; const char* label; uint16_t color; Screen target; };
const Tile TILES[] = {
    {133, 130, "Talk", PINK, Screen::TALK},    {233, 130, "Clock", CYAN, Screen::CLOCK},
    {333, 130, "Timer", YELLOW, Screen::TIMER}, {133, 233, "Alarm", ORANGE, Screen::ALARM},
    {233, 233, "Games", GREEN, Screen::GAMES}, {333, 233, "Tunes", PURPLE, Screen::TUNES},
    {183, 336, "Wi-Fi", 0x5DDF, Screen::WIFI}, {283, 336, "Setup", LIGHT, Screen::SETTINGS},
};

void drawLauncher(uint32_t) {
  gfx->fillScreen(BLACK);
  for (const Tile& t : TILES) {
    gfx->fillCircle(t.x, t.y, 44, PANEL);
    gfx->drawCircle(t.x, t.y, 44, t.color);
    gfx->drawCircle(t.x, t.y, 43, t.color);
    display::text(t.label, t.x, t.y, 2, t.color);
  }
  display::text("swipe to go back", 233, 415, 2, GREY);
}

void launcherInput(Gesture g, int16_t x, int16_t y) {
  if (g != Gesture::TAP) return;
  for (const Tile& t : TILES)
    if (display::inCircle(x, y, t.x, t.y, 48)) apps::go(t.target);
}

}  // namespace

const App launcherApp = {drawLauncher, launcherInput, Screen::FACE};
