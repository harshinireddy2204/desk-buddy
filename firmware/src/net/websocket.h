// websocket.h: a small secure WebSocket client (RFC 6455), used for the live
// voice link to the OpenAI Realtime API. Messages are JSON text; incoming
// messages of any size are collected in PSRAM. One task uses it at a time.
#pragma once
#include <Arduino.h>
#include <NetworkClientSecure.h>

class WebSocket {
 public:
  // TLS connect + upgrade handshake. Returns the HTTP status: 101 = ok,
  // 0 = network problem. On failure err gets a short reason.
  int connect(const char* host, const char* path, const char* auth_header, String& err);
  bool connected();
  void close();
  bool send(const char* text, size_t len);
  bool send(const String& s) { return send(s.c_str(), s.length()); }
  // 1 = a message is ready (valid until the next poll), 0 = nothing yet,
  // -1 = connection closed.
  int poll(const char*& msg, size_t& len, uint32_t wait_ms);

 private:
  bool readExact(uint8_t* dst, size_t n, uint32_t timeout_ms);
  bool sendFrame(uint8_t opcode, const uint8_t* data, size_t len);
  bool grow(size_t need);
  NetworkClientSecure tls_;
  char* buf_ = nullptr;
  size_t cap_ = 0, len_ = 0;
  bool open_ = false;
};
