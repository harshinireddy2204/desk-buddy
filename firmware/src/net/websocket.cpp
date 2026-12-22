#include "net/websocket.h"

#include <esp_heap_caps.h>
#include <mbedtls/base64.h>

#include "core/log.h"
#include "net/root_cas.h"

bool WebSocket::grow(size_t need) {
  if (need <= cap_) return true;
  size_t cap = cap_ ? cap_ : 8192;
  while (cap < need) cap *= 2;
  char* nb = (char*)heap_caps_realloc(buf_, cap, MALLOC_CAP_SPIRAM);
  if (!nb) return false;
  buf_ = nb;
  cap_ = cap;
  return true;
}

bool WebSocket::readExact(uint8_t* dst, size_t n, uint32_t timeout_ms) {
  const uint32_t t0 = millis();
  for (size_t got = 0; got < n;) {
    const int r = tls_.read(dst + got, n - got);
    if (r > 0) { got += r; continue; }
    if (!tls_.connected() || millis() - t0 > timeout_ms) return false;
    delay(2);
  }
  return true;
}

int WebSocket::connect(const char* host, const char* path, const char* auth_header, String& err) {
  constexpr uint32_t TIMEOUT = 12000;
  close();
  tls_.setCACert(ZORO_ROOT_CAS);
  tls_.setTimeout(TIMEOUT);
  tls_.setHandshakeTimeout(10);   // seconds
  if (!tls_.connect(host, 443, TIMEOUT)) {
    char e[100] = {0};
    const int code = tls_.lastError(e, sizeof(e));
    err = String("Secure connection failed (") + code + "): " + e;
    zlog("[ws] %s", err.c_str());
    return 0;
  }
  // Upgrade request with a random key.
  uint8_t raw[16];
  for (auto& b : raw) b = esp_random();
  unsigned char key[32];
  size_t kl = 0;
  mbedtls_base64_encode(key, sizeof(key), &kl, raw, 16);
  key[kl] = 0;
  tls_.printf("GET %s HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
              "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n%s\r\n\r\n",
              path, host, (const char*)key, auth_header);

  // Status line, then headers until an empty line.
  int status = 0;
  const uint32_t t0 = millis();
  for (bool first = true;;) {
    if (millis() - t0 > TIMEOUT) { err = "OpenAI did not answer"; close(); return 0; }
    if (!tls_.available()) { if (!tls_.connected()) break; delay(5); continue; }
    String line = tls_.readStringUntil('\n');
    line.trim();
    if (first) { status = line.substring(line.indexOf(' ') + 1).toInt(); first = false; continue; }
    if (!line.length()) break;
  }
  if (status != 101) {
    // Pull the "message" out of the JSON error body, if there is one.
    String body;
    for (const uint32_t t1 = millis(); millis() - t1 < 1500 && body.length() < 600; delay(5))
      while (tls_.available() && body.length() < 600) body += (char)tls_.read();
    const int m = body.indexOf("\"message\"");
    const int q1 = m >= 0 ? body.indexOf('"', body.indexOf(':', m) + 1) : -1;
    const int q2 = q1 >= 0 ? body.indexOf('"', q1 + 1) : -1;
    err = q2 > q1 ? body.substring(q1 + 1, q2) : String("OpenAI error ") + status;
    close();
    return status;
  }
  open_ = true;
  return 101;
}

bool WebSocket::connected() { return open_ && tls_.connected(); }

void WebSocket::close() {
  if (open_ && tls_.connected()) {
    const uint8_t normal[2] = {0x03, 0xE8};   // close code 1000
    sendFrame(0x8, normal, 2);
  }
  open_ = false;
  tls_.stop();
}

// Client frames must be masked with a random 4-byte key (RFC 6455 5.3).
bool WebSocket::sendFrame(uint8_t opcode, const uint8_t* data, size_t len) {
  uint8_t hdr[14];
  size_t h = 0;
  hdr[h++] = 0x80 | opcode;
  if (len < 126) {
    hdr[h++] = 0x80 | len;
  } else if (len < 65536) {
    hdr[h++] = 0x80 | 126;
    hdr[h++] = len >> 8;
    hdr[h++] = len;
  } else {
    hdr[h++] = 0x80 | 127;
    for (int i = 7; i >= 0; i--) hdr[h++] = i >= 4 ? 0 : len >> (8 * i);
  }
  const uint32_t r = esp_random();
  const uint8_t* mask = (const uint8_t*)&r;
  memcpy(hdr + h, mask, 4);
  h += 4;
  if (tls_.write(hdr, h) != h) return false;

  static uint8_t* chunk = (uint8_t*)heap_caps_malloc(2048, MALLOC_CAP_SPIRAM);
  for (size_t off = 0; off < len;) {
    const size_t n = min((size_t)2048, len - off);
    for (size_t i = 0; i < n; i++) chunk[i] = data[off + i] ^ mask[(off + i) & 3];
    const uint32_t t0 = millis();
    for (size_t w = 0; w < n;) {
      const size_t k = tls_.write(chunk + w, n - w);
      if (k > 0) { w += k; continue; }
      if (!tls_.connected() || millis() - t0 > 8000) return false;
      delay(2);
    }
    off += n;
  }
  return true;
}

bool WebSocket::send(const char* text, size_t len) {
  if (!connected()) return false;
  if (!sendFrame(0x1, (const uint8_t*)text, len)) open_ = false;
  return open_;
}

int WebSocket::poll(const char*& msg, size_t& len, uint32_t wait_ms) {
  if (!connected()) return -1;
  for (const uint32_t t0 = millis(); !tls_.available(); delay(2)) {
    if (!tls_.connected()) { open_ = false; return -1; }
    if (millis() - t0 >= wait_ms) return 0;
  }
  auto lost = [this]() { open_ = false; return -1; };
  len_ = 0;
  for (;;) {                                         // a message may come in fragments
    uint8_t h[2];
    if (!readExact(h, 2, 8000)) return lost();
    const bool fin = h[0] & 0x80;
    const uint8_t op = h[0] & 0x0F;
    uint64_t n = h[1] & 0x7F;
    if (n >= 126) {
      uint8_t e[8];
      const int bytes = n == 126 ? 2 : 8;
      if (!readExact(e, bytes, 8000)) return lost();
      n = 0;
      for (int i = 0; i < bytes; i++) n = (n << 8) | e[i];
    }
    if (h[1] & 0x80) { uint8_t k[4]; if (!readExact(k, 4, 8000)) return lost(); }   // servers don't mask
    if (n > 8 * 1024 * 1024 || op == 0x8) { tls_.stop(); return lost(); }          // too big / close
    if (op == 0x9 || op == 0xA) {                    // ping / pong
      uint8_t p[125];
      if (n > sizeof(p) || !readExact(p, n, 8000)) return lost();
      if (op == 0x9) sendFrame(0xA, p, n);
      if (!len_) return 0;
      continue;
    }
    if (!grow(len_ + n + 1) || !readExact((uint8_t*)buf_ + len_, n, 15000)) return lost();
    len_ += n;
    if (fin) break;
  }
  buf_[len_] = 0;
  msg = buf_;
  len = len_;
  return 1;
}
