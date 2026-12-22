// games.h: the Games menu and four small games: Dice, XO (tic-tac-toe
// against Zoro), Rock Paper Scissors and Quick (a reaction test).
#pragma once
#include <stdint.h>

namespace games {

void rollDice(uint8_t result = 0);   // 0 = random; shaking Zoro or the AI also rolls

}  // namespace games
