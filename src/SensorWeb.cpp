#include "SensorWeb.h"

static const char PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SensorWeb</title>
<script src="https://cdn.jsdelivr.net/npm/chart.js@4.4.1/dist/chart.umd.min.js"></script>
<style>
body{font-family:sans-serif;margin:16px}
#cards{display:flex;flex-wrap:wrap;gap:8px;margin-bottom:12px}
.card{border:1px solid #8884;border-radius:8px;padding:8px 14px;min-width:120px}
.card small{display:block;opacity:.7}
.card b{font-size:1.4em}
#st{opacity:.7}
#devs{display:grid;grid-template-columns:repeat(auto-fit,minmax(130px,1fr));gap:8px;margin:8px 0 16px}
.dev{padding:14px 8px;border:1px solid #8886;border-radius:8px;background:#8882;color:inherit;font-size:1em;cursor:pointer}
.dev b{display:block;font-size:1.3em;margin-top:4px}
.dev.on{background:#2e9d4f;border-color:#2e9d4f;color:#fff}
.dev:disabled{opacity:.6}
</style></head><body>
<h3>Dữ liệu cảm biến <span id="st">(đang kết nối...)</span></h3>
<div id="cards"></div>
<h3>Điều khiển thiết bị</h3>
<div id="devs"></div>
<canvas id="c"></canvas>
<script>
const MAXP=__MAXP__;
let chart,devState=[];
Promise.all([
  fetch("/fields").then(r=>r.json()),
  fetch("/devices").then(r=>r.json())
]).then(([names,devs])=>{
  const cards=document.getElementById("cards");
  names.forEach((n,i)=>{
    cards.insertAdjacentHTML("beforeend",
      `<div class="card"><small>${n}</small><b id="v${i}">-</b></div>`);
  });
  const box=document.getElementById("devs");
  devs.forEach((d,i)=>{
    box.insertAdjacentHTML("beforeend",
      `<button class="dev" id="d${i}" onclick="toggleDev(${i})"><span>${d.n}</span><b>-</b></button>`);
  });
  setDevs(devs.map(d=>d.s));
  chart=new Chart(document.getElementById("c"),{type:"line",
    data:{labels:[],datasets:names.map(n=>({label:n,data:[],tension:.3,pointRadius:0}))},
    options:{animation:false}});
  connect();
});
function setDevs(arr){
  devState=arr;
  arr.forEach((s,i)=>{
    const b=document.getElementById("d"+i); if(!b) return;
    b.classList.toggle("on",!!s);
    b.querySelector("b").textContent=s?"ON":"OFF";
  });
}
function toggleDev(i){
  const b=document.getElementById("d"+i); b.disabled=true;
  fetch(`/dev?id=${i}&s=${devState[i]?0:1}`,{method:"POST"})
    .then(r=>r.json()).then(d=>setDevs(d.dev)).catch(()=>{})
    .finally(()=>{b.disabled=false});
}
function connect(){
  const ws=new WebSocket((location.protocol==="https:"?"wss://":"ws://")+location.host+"/ws");
  ws.onopen=()=>document.getElementById("st").textContent="(đã kết nối)";
  ws.onclose=()=>{document.getElementById("st").textContent="(mất kết nối, thử lại...)";setTimeout(connect,2000)};
  ws.onmessage=e=>{
    const d=JSON.parse(e.data);
    if(!Array.isArray(d)){ if(d.dev) setDevs(d.dev); return; }
    chart.data.labels.push(new Date().toLocaleTimeString());
    d.forEach((v,i)=>{
      const el=document.getElementById("v"+i); if(el) el.textContent=v;
      if(chart.data.datasets[i]) chart.data.datasets[i].data.push(v);
    });
    if(chart.data.labels.length>MAXP){
      chart.data.labels.shift();
      chart.data.datasets.forEach(s=>s.data.shift());
    }
    chart.update();
  };
}
</script></body></html>
)rawliteral";

static String jsonEscape(String s) {
  s.replace("\\", "\\\\");
  s.replace("\"", "\\\"");
  return s;
}

SensorWeb::SensorWeb(uint16_t port) : server_(port), ws_("/ws") {}

void SensorWeb::addField(const String &name) { fields_.push_back(name); }

size_t SensorWeb::addDevice(const String &name) {
  devNames_.push_back(name);
  devStates_.push_back(0);
  return devStates_.size() - 1;
}

bool SensorWeb::begin(const char *ssid, const char *pass, uint32_t timeoutMs) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, pass);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - t0 > timeoutMs) return false;
    delay(250);
  }
  startServer();
  return true;
}

String SensorWeb::deviceStateJson() const {
  String s = "{\"dev\":[";
  for (size_t i = 0; i < devStates_.size(); i++) {
    if (i) s += ",";
    s += devStates_[i] ? "1" : "0";
  }
  s += "]}";
  return s;
}

bool SensorWeb::deviceState(size_t index) const {
  return index < devStates_.size() && devStates_[index];
}

void SensorWeb::setDeviceState(size_t index, bool on) {
  if (index >= devStates_.size()) return;
  if ((bool)devStates_[index] == on) return;  // khong doi thi bo qua
  devStates_[index] = on ? 1 : 0;
  if (deviceCb_) deviceCb_(index, on);
  ws_.textAll(deviceStateJson());             // dong bo moi trinh duyet dang mo
}

void SensorWeb::startServer() {
  if (started_) return;
  started_ = true;

  // Khi co trinh duyet moi (hoac ket noi lai) ket noi WebSocket: gui ngay trang thai thiet bi
  ws_.onEvent([this](AsyncWebSocket *, AsyncWebSocketClient *client, AwsEventType type,
                     void *, uint8_t *, size_t) {
    if (type == WS_EVT_CONNECT) client->text(deviceStateJson());
  });
  server_.addHandler(&ws_);

  server_.on("/", HTTP_GET, [this](AsyncWebServerRequest *req) {
    String html = FPSTR(PAGE);
    html.replace("__MAXP__", String(maxPoints_));
    req->send(200, "text/html; charset=utf-8", html);
  });

  server_.on("/fields", HTTP_GET, [this](AsyncWebServerRequest *req) {
    String s = "[";
    for (size_t i = 0; i < fields_.size(); i++) {
      if (i) s += ",";
      s += "\"" + jsonEscape(fields_[i]) + "\"";
    }
    s += "]";
    req->send(200, "application/json; charset=utf-8", s);
  });

  // Danh sach thiet bi + trang thai hien tai: [{"n":"Device 1","s":0},...]
  server_.on("/devices", HTTP_GET, [this](AsyncWebServerRequest *req) {
    String s = "[";
    for (size_t i = 0; i < devNames_.size(); i++) {
      if (i) s += ",";
      s += "{\"n\":\"" + jsonEscape(devNames_[i]) + "\",\"s\":" + (devStates_[i] ? "1" : "0") + "}";
    }
    s += "]";
    req->send(200, "application/json; charset=utf-8", s);
  });

  // Bat/tat thiet bi: POST /dev?id=0&s=1
  server_.on("/dev", HTTP_POST, [this](AsyncWebServerRequest *req) {
    if (!req->hasParam("id") || !req->hasParam("s")) {
      req->send(400, "text/plain", "missing id or s");
      return;
    }
    int id = req->getParam("id")->value().toInt();
    int s  = req->getParam("s")->value().toInt();
    if (id < 0 || id >= (int)devStates_.size()) {
      req->send(400, "text/plain", "bad id");
      return;
    }
    setDeviceState((size_t)id, s != 0);
    req->send(200, "application/json", deviceStateJson());
  });

  server_.begin();
}

void SensorWeb::send(const float *values, size_t n) {
  ws_.cleanupClients();
  if (ws_.count() == 0) return;

  String s = "[";
  for (size_t i = 0; i < n; i++) {
    if (i) s += ",";
    s += String(values[i], 2);
  }
  s += "]";
  ws_.textAll(s);
}

void SensorWeb::send(std::initializer_list<float> values) {
  send(values.begin(), values.size());
}