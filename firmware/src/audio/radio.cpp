#include "audio/radio.h"

#include <mutex>
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <freertos/idf_additions.h>

#include "AudioFileSourceBuffer.h"
#include "AudioFileSourceICYStream.h"
#include "AudioGeneratorMP3a.h"
#include "AudioOutput.h"
#include "audio/audio.h"
#include "config.h"
#include "core/log.h"
#include "core/url.h"
#include "net/root_cas.h"

namespace {

// The MP3 decoder hands us samples at the station's rate (often 44.1 kHz,
// stereo). This "output" averages them down to AUDIO_RATE for Zoro's speaker.
class ZoroOut : public AudioOutput {
 public:
  bool begin() override { pos_ = 0; n_ = 0; return true; }
  bool SetRate(int hz) override { step_ = (hz > 0 ? hz : 44100) / float(AUDIO_RATE); return true; }
  bool SetChannels(int ch) override { ch_ = ch; return true; }
  bool ConsumeSample(int16_t s[2]) override {
    acc_ += ch_ == 1 ? s[0] : (s[0] + s[1]) / 2;
    accn_++;
    if ((pos_ += 1.0f) < step_) return true;
    pos_ -= step_;
    const int16_t v = constrain(acc_ / accn_ * 7 / 10, -32768, 32767);   // 70 % volume
    acc_ = accn_ = 0;
    buf_[2 * n_] = buf_[2 * n_ + 1] = v;
    if (++n_ == 256) { audio::playStereo(buf_, n_); n_ = 0; }
    return true;
  }
  bool stop() override { if (n_) audio::playStereo(buf_, n_); n_ = 0; return true; }

 private:
  int ch_ = 2;
  float step_ = 44100 / float(AUDIO_RATE), pos_ = 0;
  int32_t acc_ = 0, accn_ = 0;
  int16_t buf_[512];
  size_t n_ = 0;
};

std::mutex mux;                    // guards the Strings below (shared between tasks)
String queued_name, queued_url, play_name, play_url, now_name;
volatile bool want_play = false, want_stop = false, is_playing = false;

void radioTask(void*) {
  AudioFileSourceICYStream* src = nullptr;
  AudioFileSourceBuffer* buf = nullptr;
  AudioGeneratorMP3a* mp3 = nullptr;
  ZoroOut out;
  auto close = [&]() {
    if (mp3) { mp3->stop(); delete mp3; mp3 = nullptr; }
    delete buf; buf = nullptr;
    delete src; src = nullptr;
    is_playing = false;
    audio::setMusicPlaying(false);
  };
  for (;;) {
    if (want_stop) { want_stop = false; if (is_playing) zlog("[radio] stopped (tap, talk or alarm)"); close(); }
    if (want_play) {
      want_play = false;
      close();
      String url, name;
      {
        std::lock_guard<std::mutex> lock(mux);
        url = play_url;
        name = play_name;
      }
      zlog("[radio] %s (%s)", name.c_str(), url.c_str());
      src = new AudioFileSourceICYStream(url.c_str());
      if (src->isOpen()) {
        buf = new AudioFileSourceBuffer(src, 24 * 1024);
        mp3 = new AudioGeneratorMP3a();
        audio::setMusicPlaying(true);
        is_playing = mp3->begin(buf, &out);
        now_name = name;
      }
      if (!is_playing) { zlog("[radio] could not play the stream"); close(); }
    }
    if (mp3 && mp3->isRunning()) {
      if (!mp3->loop()) { zlog("[radio] stream ended"); close(); }
    } else {
      if (is_playing) { zlog("[radio] decoder stopped (stream data ran out)"); close(); }
      vTaskDelay(pdMS_TO_TICKS(20));
    }
  }
}


}  // namespace

namespace radio {

void begin() {
  // Stack in PSRAM: keeps internal RAM free for secure (TLS) connections.
  xTaskCreatePinnedToCoreWithCaps(radioTask, "radio", 10240, nullptr, 1, nullptr, 0,
                                  MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

// Tries the query as a genre ("jazz") first, then as a station name ("BBC").
// Only plain-http MP3 streams up to 192 kbps: easy to decode on the ESP32.
bool find(const String& query, String& name, String& url, String& err) {
  String q = query;
  q.toLowerCase();
  q.replace(" radio", "");
  q.replace(" music", "");
  q.trim();
  for (const char* field : {"tag=", "name="}) {
    NetworkClientSecure tls;
    tls.setCACert(ZORO_ROOT_CAS);
    HTTPClient http;
    http.setTimeout(10000);
    http.begin(tls, String("https://de1.api.radio-browser.info/json/stations/search?") + field +
                        urlEncode(q) + "&codec=MP3&hidebroken=true&order=clickcount&reverse=true&limit=15");
    http.setUserAgent("ZoroDeskRobot/3");
    const int code = http.GET();
    if (code != 200) { err = String("radio directory error ") + code; http.end(); continue; }
    JsonDocument filter;
    filter[0]["name"] = true;
    filter[0]["url_resolved"] = true;
    filter[0]["bitrate"] = true;
    JsonDocument doc;
    deserializeJson(doc, http.getString(), DeserializationOption::Filter(filter));
    http.end();
    for (JsonObject st : doc.as<JsonArray>()) {
      const char* u = st["url_resolved"] | "";
      if (strncmp(u, "http://", 7) != 0 || (st["bitrate"] | 0) > 192) continue;
      name = st["name"] | "radio";
      name.trim();
      url = u;
      return true;
    }
  }
  if (!err.length()) err = "no matching station found";
  return false;
}

void queue(const String& name, const String& url) {
  std::lock_guard<std::mutex> lock(mux);
  queued_name = name;
  queued_url = url;
}

bool hasQueued() {
  std::lock_guard<std::mutex> lock(mux);
  return queued_url.length() > 0;
}

void startQueued() {
  std::lock_guard<std::mutex> lock(mux);
  play_name = queued_name;
  play_url = queued_url;
  queued_url = "";
  want_play = true;
}

void stop() { want_stop = true; }
bool playing() { return is_playing; }
String station() { return now_name; }

}  // namespace radio
