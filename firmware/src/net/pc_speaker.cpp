#include "net/pc_speaker.h"

#include <NetworkServer.h>
#include <WiFi.h>
#include <freertos/idf_additions.h>
#include <mbedtls/base64.h>
#include <mbedtls/sha1.h>

#include "audio/audio.h"
#include "config.h"
#include "core/log.h"

namespace {

NetworkServer server(81);
NetworkClient browser;
volatile bool is_connected = false;
volatile bool nudge_page = false;

// Text (opcode 1), binary (2) or ping (9) frame. Browsers insist on the shortest length encoding.
bool sendFrame(uint8_t opcode, const uint8_t* data, size_t len) {
  const uint8_t hdr[4] = {(uint8_t)(0x80 | opcode), len < 126 ? (uint8_t)len : (uint8_t)126, (uint8_t)(len >> 8), (uint8_t)len};
  const size_t hl = len < 126 ? 2 : 4;
  if (browser.write(hdr, hl) != hl) return false;
  const uint32_t t0 = millis();
  for (size_t off = 0; off < len;) {
    const size_t w = browser.write(data + off, len - off);
    if (w > 0) { off += w; continue; }
    if (!browser.connected() || millis() - t0 > 2000) return false;
    delay(2);
  }
  return true;
}

// WebSocket handshake: answer the browser's key with SHA1(key + magic) in base64.
bool handshake(NetworkClient& c) {
  String key;
  for (const uint32_t t0 = millis(); millis() - t0 < 3000;) {
    if (!c.available()) { delay(5); continue; }
    String line = c.readStringUntil('\n');
    line.trim();
    if (!line.length()) break;
    if (line.substring(0, 18).equalsIgnoreCase("sec-websocket-key:")) { key = line.substring(18); key.trim(); }
  }
  if (!key.length()) return false;
  key += "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  unsigned char sha[20], accept[40];
  size_t n = 0;
  mbedtls_sha1((const unsigned char*)key.c_str(), key.length(), sha);
  mbedtls_base64_encode(accept, sizeof(accept) - 1, &n, sha, 20);
  accept[n] = 0;
  c.printf("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
           "Sec-WebSocket-Accept: %s\r\n\r\n", (const char*)accept);
  return true;
}

void drop() {
  if (is_connected) zlog("[pc speaker] browser left");
  is_connected = false;
  browser.stop();
  audio::mirror(false);
}

void speakerTask(void*) {
  while (WiFi.status() != WL_CONNECTED) vTaskDelay(pdMS_TO_TICKS(500));
  server.begin();
  constexpr size_t FRAME = AUDIO_RATE / 50;          // 20 ms of sound per WebSocket frame
  int16_t pcm[FRAME];
  uint32_t last_ping = 0;
  for (;;) {
    NetworkClient incoming = server.accept();
    if (incoming && handshake(incoming)) {           // newest browser wins
      if (is_connected) browser.stop();
      browser = incoming;
      browser.setNoDelay(true);
      is_connected = true;
      audio::mirror(true);
      zlog("[pc speaker] browser connected");
    } else if (incoming) {
      incoming.stop();
    }
    if (!is_connected) { vTaskDelay(pdMS_TO_TICKS(50)); continue; }
    if (!browser.connected()) { drop(); continue; }
    while (browser.available()) browser.read();      // nothing to read: the page only listens
    if (nudge_page) {                                // "check /yt now"
      nudge_page = false;
      if (!sendFrame(0x1, (const uint8_t*)"poll", 4)) { drop(); continue; }
    }
    if (audio::mirrorTakeFlush() && !sendFrame(0x1, (const uint8_t*)"flush", 5)) { drop(); continue; }
    const size_t n = audio::mirrorRead(pcm, FRAME, 20);
    if (n && !sendFrame(0x2, (const uint8_t*)pcm, n * 2)) drop();
    if (!n && millis() - last_ping > 5000) {         // keep the link alive
      last_ping = millis();
      if (!sendFrame(0x9, nullptr, 0)) drop();
    }
  }
}

}  // namespace

namespace pcspeaker {

void begin() {
  xTaskCreatePinnedToCoreWithCaps(speakerTask, "pcspk", 6144, nullptr, 1, nullptr, 0,
                                  MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

bool connected() { return is_connected; }
void nudge() { nudge_page = true; }

}  // namespace pcspeaker
