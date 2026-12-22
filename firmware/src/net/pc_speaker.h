// pc_speaker.h: streams everything Zoro plays to a browser, so a PC or phone
// can be Zoro's speaker (Zoro's own speaker wire broke). Open
// http://<Zoro's IP>/speaker and press Start. Audio travels as binary
// WebSocket frames (24 kHz mono, 16-bit) on port 81. Text frames are signals:
// "poll" = a command waits at /yt, "flush" = drop queued sound (Zoro was interrupted).
#pragma once

namespace pcspeaker {

void begin();
bool connected();                              // a browser has the page open
void nudge();                                  // tells the page to ask for a command now

}  // namespace pcspeaker
