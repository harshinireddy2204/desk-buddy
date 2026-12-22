#include "net/web.h"

#include <DNSServer.h>
#include <HTTPUpdateServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>

#include "config.h"
#include "core/log.h"
#include "net/net.h"

namespace {

WebServer server(80);
DNSServer dns;                 // setup mode: every address leads to the setup page
HTTPUpdateServer updater;
bool setup_mode = false;
String nearby_networks;        // <option> list for the Wi-Fi name field

const char STYLE[] = R"(<!doctype html><html><head><meta name=viewport content="width=device-width,initial-scale=1">
<title>Zoro</title><style>body{font-family:system-ui,sans-serif;max-width:520px;margin:auto;padding:16px;background:#111;color:#eee}
label{display:block;margin-top:14px;font-weight:600}input,select{width:100%;padding:10px;margin-top:4px;font-size:16px;border-radius:8px;
border:1px solid #555;background:#222;color:#eee;box-sizing:border-box}small{color:#aaa}button{margin-top:20px;width:100%;padding:14px;
font-size:18px;border:0;border-radius:10px;background:#3b82f6;color:#fff}.card{background:#1b1b1b;padding:12px 14px;border-radius:10px;
margin-top:12px}a{color:#7cb3ff}</style></head><body>)";

// The PC speaker page. Two jobs:
//  1. Plays the 24 kHz audio Zoro streams on port 81 (see pc_speaker.cpp) through
//     ONE continuous player: chunks go into a ring buffer, and the sound card pulls
//     from it at a steady rate. Playback starts once 0.25 s is buffered (a cushion
//     for Wi-Fi hiccups), fades out on an empty buffer instead of clicking, never
//     lags more than 1 s, and empties at once on "flush" (Zoro was interrupted).
//     The audio context runs at 24 kHz itself, so the browser converts the rate
//     once, smoothly, instead of per chunk.
//  2. Plays YouTube songs Zoro asks for (see ai/youtube.h), with YouTube's official
//     embedded player (visible, as YouTube's rules require), signed in as whoever
//     uses this browser. Every second it asks GET /yt for a command
//     ({"cmd":"play","ids":[...],"title":...} or {"cmd":"stop"}) and reports what
//     the player does at GET /yt/state. A video that refuses to play here is
//     skipped; if all do (label music often does, code 150), the song opens on
//     youtube.com in the "Zoro's YouTube" tab, which Start opened. A "poll" text
//     frame means "a command is waiting": background tabs poll slowly.
const char SPEAKER_PAGE[] = R"(<meta name=referrer content=strict-origin-when-cross-origin>
<h1>Zoro speaker</h1><p>Zoro's voice and the songs he plays come out of this device.</p>
<button id=b>Start Zoro sound</button><p id=s>Not started</p><div id=yt></div><p id=t></p>
<small>Keep this tab open. Tap Zoro's face to stop a song.</small><script>
let ctx,player,ready=false,ids=[],idx=0,check,title='',ytwin=null,external=false;const s=document.getElementById('s'),t=document.getElementById('t');
const say=(m,d)=>fetch('/yt/state?s='+m+'&d='+encodeURIComponent(d||'')).catch(()=>{});
window.onerror=m=>say('error','page script: '+m);
function makePlayer(){if(player)return;player=new YT.Player('yt',{width:'480',height:'270',playerVars:{playsinline:1},
events:{onReady:()=>{ready=true},
onStateChange:e=>{const m={1:'playing',2:'paused',0:'ended',3:'loading'}[e.data];if(m)say(m)},
onError:e=>{clearTimeout(check);say('error','video '+ids[idx]+' code '+e.data);if(++idx<ids.length)load();
else playOnYouTube()}}})}
function playOnYouTube(){clearTimeout(check);const url='https://www.youtube.com/watch?v='+ids[0];
if(ytwin&&!ytwin.closed){ytwin.location.href=url;external=true;t.textContent='Playing on youtube.com in the Zoro\'s YouTube tab: '+title;say('external')}
else{t.innerHTML='';const a=document.createElement('a');a.href=url;a.target='_blank';
a.textContent='YouTube only plays this song on its own site: open it on YouTube';t.append(a);say('error','no YouTube tab')}}
// Register the ready callback BEFORE loading YouTube's script: from the cache it
// can finish instantly, and a callback defined later would never be called.
window.onYouTubeIframeAPIReady=makePlayer;if(window.YT&&YT.Player)makePlayer();
{const api=document.createElement('script');api.src='https://www.youtube.com/iframe_api';document.head.append(api)}
function load(){player.loadVideoById(ids[idx]);clearTimeout(check);check=setTimeout(()=>{const st=player.getPlayerState();
if(st!=1&&st!=3){say('blocked','state '+st);t.textContent='Click the video to start it (the browser blocked autoplay)'}},7000)}
function command(c){if(c.cmd=='play'){title=c.title;t.textContent='Now playing: '+title;ids=c.ids;idx=0;load()}
if(c.cmd=='stop'){clearTimeout(check);player.stopVideo();if(external&&ytwin&&!ytwin.closed)ytwin.location.href='about:blank';
external=false;t.textContent='';say('stopped')}}
const poll=()=>fetch('/yt?ready='+(ready?1:0)).then(r=>r.json()).then(c=>{if(c.cmd&&ready)command(c)}).catch(()=>{});
setInterval(poll,1000);
// Continuous player. q = ring buffer of samples; w/r = write/read counters;
// g = output gain, eased toward its target so starts and stops never click.
const Q=1<<17,q=new Float32Array(Q),START=7200,MAXLAG=28800;let w=0,r=0,primed=false,g=0,last=0,gaps=0,step=1,frac=0,gapAt=0;
function makePlayer24(){try{ctx=new AudioContext({sampleRate:24000,latencyHint:'playback'})}catch(e){ctx=new AudioContext()}
step=24000/ctx.sampleRate;const p=ctx.createScriptProcessor(2048,0,1);
p.onaudioprocess=e=>{const o=e.outputBuffer.getChannelData(0);if(w-r>MAXLAG)r=w-START;if(!primed&&w-r>=START)primed=true;
for(let i=0;i<o.length;i++){const have=w-r;if(primed&&have<2){primed=false;gapAt=performance.now()}
g+=((primed?Math.min(1,have/240):0)-g)/96;
if(primed){const a=q[r&(Q-1)];last=a+(q[(r+1)&(Q-1)]-a)*frac;frac+=step;while(frac>=1){frac-=1;r++}}
o[i]=last*g}};
p.connect(ctx.destination)}
function flush(){r=w;primed=false;gapAt=0}
function connect(){const ws=new WebSocket('ws://'+location.hostname+':81/');ws.binaryType='arraybuffer';
ws.onopen=()=>s.textContent='Connected. Zoro plays here.';ws.onclose=()=>{s.textContent='Reconnecting...';flush();setTimeout(connect,2000)};
ws.onmessage=e=>{if(typeof e.data=='string'){if(e.data=='poll')poll();if(e.data=='flush')flush();return}
const pcm=new Int16Array(e.data);for(let i=0;i<pcm.length;i++)q[(w+i)&(Q-1)]=pcm[i]/32768;w+=pcm.length;
if(gapAt&&performance.now()-gapAt<400)gaps++;gapAt=0;if(gaps)s.textContent='Connected. Zoro plays here. (Wi-Fi gaps: '+gaps+')'}}
document.getElementById('b').onclick=()=>{if(!ctx){makePlayer24();connect()}ctx.resume();
if(!ytwin||ytwin.closed){ytwin=window.open('','zoro_youtube');try{if(ytwin.location.href=='about:blank')
ytwin.document.write("<title>Zoro's YouTube</title><body style='font:20px sans-serif;background:#111;color:#eee'>"+
"Zoro plays songs here that YouTube won't play inside the speaker page. Keep this tab open.")}catch(e){}window.focus()}
document.getElementById('b').textContent='Running'};
</script></body></html>)";

String esc(const String& in) {
  String o;
  for (char c : in) {
    if (c == '&') o += "&amp;";
    else if (c == '<') o += "&lt;";
    else if (c == '"') o += "&quot;";
    else o += c;
  }
  return o;
}

bool allowed() {
  if (setup_mode) return true;                    // the hotspot has its own password
  if (server.authenticate("zoro", net::cfg().page_pass.c_str())) return true;
  server.requestAuthentication();
  return false;
}

String input(const char* label, const char* name, const String& value, const char* type = "text",
             const String& placeholder = "") {
  return String("<label>") + label + "</label><input name=" + name + " type=" + type + " value=\"" + esc(value) +
         "\" placeholder=\"" + esc(placeholder) + "\">";
}

void settingsPage() {
  if (!allowed()) return;
  const NetConfig& c = net::cfg();
  String h = STYLE;
  h += "<h1>Zoro setup</h1><div class=card>Status: ";
  h += setup_mode ? "setup hotspot" : (net::online() ? "online at " + net::ip() : "not connected");
  h += "<br>OpenAI key: " + esc(net::keyHint()) + "<br>Firmware: " ZORO_VERSION "</div><form method=post action=/save>";
  h += "<label>Home Wi-Fi name</label><input name=ssid list=nets required value=\"" + esc(c.ssid) +
       "\"><datalist id=nets>" + nearby_networks + "</datalist><small>2.4 GHz networks only.</small>";
  h += input("Wi-Fi password", "pass", "", "password", c.pass.length() ? "(saved, leave empty to keep)" : "");
  h += input("OpenAI API key", "key", "", "password", net::hasKey() ? "(saved, leave empty to keep)" : "sk-...");
  h += input("YouTube API key (optional)", "ytkey", "", "password", c.yt_key.length() ? "(saved, leave empty to keep)" : "makes song search faster and more reliable");
  h += input("Your name", "name", c.name);
  h += "<label>Zoro's voice</label><select name=voice>";
  for (const char* v : {"marin", "cedar", "coral", "sage", "shimmer", "ballad", "alloy", "ash", "echo", "verse"})
    h += String("<option") + (c.voice == v ? " selected>" : ">") + v + "</option>";
  h += "</select><label>Temperature</label><select name=degF>";
  h += String("<option value=1") + (c.fahrenheit ? " selected" : "") + ">Fahrenheit</option>";
  h += String("<option value=0") + (c.fahrenheit ? "" : " selected") + ">Celsius</option></select>";
  h += input("Weather latitude", "lat", String(c.lat, 4)) + input("Weather longitude", "lon", String(c.lon, 4));
  h += input("OpenAI voice model", "model", c.model);
  h += input("Password for this page", "ppass", "", "password", "(leave empty to keep)");
  h += "<button>Save and restart Zoro</button></form>";
  if (!setup_mode)
    h += "<div class=card><a href=/log>Log</a> &middot; <a href=/speaker>PC speaker</a> &middot; "
         "<a href=/update>Firmware update</a></div>";
  server.send(200, "text/html", h + "</body></html>");
}

void save() {
  if (!allowed()) return;
  Preferences p;
  p.begin("zoro_net", false);
  // Text fields; secret fields left empty keep their saved value.
  const struct { const char* field; bool keep_if_empty; } fields[] = {
      {"ssid", false}, {"pass", true}, {"key", true}, {"ytkey", true}, {"name", false}, {"voice", true}, {"model", true}, {"ppass", true}};
  for (const auto& f : fields) {
    String v = server.arg(f.field);
    v.trim();
    if (server.hasArg(f.field) && (v.length() || !f.keep_if_empty)) p.putString(f.field, v);
  }
  if (server.hasArg("lat")) p.putFloat("lat", server.arg("lat").toFloat());
  if (server.hasArg("lon")) p.putFloat("lon", server.arg("lon").toFloat());
  if (server.hasArg("degF")) p.putBool("degF", server.arg("degF") == "1");
  p.end();
  server.send(200, "text/html", String(STYLE) +
              "<div class=card><b>Saved!</b> Zoro restarts and joins your Wi-Fi. Its address is shown on "
              "Zoro's Wi-Fi screen.</div></body></html>");
  delay(1500);
  ESP.restart();
}

}  // namespace

namespace web {

void scanNearbyNetworks() {
  const int n = WiFi.scanNetworks();
  for (int i = 0; i < n && i < 20; i++) nearby_networks += "<option value=\"" + esc(WiFi.SSID(i)) + "\">";
  WiFi.scanDelete();
}

void begin(bool setup) {
  setup_mode = setup;
  if (setup_mode) dns.start(53, "*", WiFi.softAPIP());
  server.on("/", HTTP_GET, settingsPage);
  server.on("/save", HTTP_POST, save);
  server.on("/log", HTTP_GET, []() {
    if (allowed()) server.send(200, "text/plain; charset=utf-8", "Zoro " ZORO_VERSION " log (newest last)\n\n" + zlogText());
  });
  server.on("/speaker", HTTP_GET, []() { server.send(200, "text/html", String(STYLE) + SPEAKER_PAGE); });
  server.onNotFound([]() {                       // phones look for a login page: send them to setup
    if (!setup_mode) { server.send(404, "text/plain", "Not found"); return; }
    server.sendHeader("Location", "http://192.168.4.1/", true);
    server.send(302, "text/plain", "");
  });
  if (!setup_mode) updater.setup(&server, "/update", "zoro", net::cfg().page_pass);
  server.begin();
}

void route(const char* path, String (*handler)()) {
  server.on(path, HTTP_GET, [handler]() { server.send(200, "application/json", handler()); });
}

String arg(const char* name) { return server.arg(name); }

void handle() {
  if (setup_mode) dns.processNextRequest();
  server.handleClient();
}

}  // namespace web
