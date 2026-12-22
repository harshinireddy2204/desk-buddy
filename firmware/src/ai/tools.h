// tools.h: the "tools" the AI may call while talking: set a timer, play the
// radio, search the web, show an emotion...
//
// Tools run inside the talk task. Anything that changes the robot (screen,
// saved settings, sounds) is NOT done there: it becomes an Action in a queue,
// and the main loop carries it out. That keeps all screen drawing and flash
// writes in one place (the main loop).
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

struct Action {
  enum Type : uint8_t { SET_TIMER, CANCEL_TIMER, SET_ALARM, CANCEL_ALARM, PLAY_TUNE,
                        STOP_SOUND, SET_VOLUME, EMOTION, ROLL_DICE } type;
  int32_t a = 0, b = 0;
};

namespace tools {

void begin();
void describe(JsonArray list);                        // tool list for the OpenAI session
String run(const char* name, const char* args_json);  // result text goes back to the AI
bool takeAction(Action& out);                         // main loop: next thing to do

String status();                                      // "Date: ... Time: ... Weather: ..."
String askWeb(const String& prompt);                  // OpenAI with web search; "" on failure

}  // namespace tools
