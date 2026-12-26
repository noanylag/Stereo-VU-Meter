#include "web_setup.h"
#include "config.h"
#include "display_mgr.h"
#include "audio_input.h"
#include "vu_renderer.h"
#include <WiFi.h>

#include <WebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>

namespace {
WebServer server(80);


File uploadFile;
String uploadTargetDir;
size_t expectedUploadSize = 0;
bool uploadOk = false;

const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>NoanyLag VU Setup</title>
<style>
body{font-family:sans-serif;background:#141414;color:#eee;max-width:640px;margin:auto;padding:14px}
h2{color:#f5b041;margin-bottom:6px}
.card{background:#202020;border:1px solid #333;border-radius:8px;padding:12px;margin-bottom:14px}
label{display:block;margin:8px 0 4px;font-size:13px;color:#bbb}
select,input,button{width:100%;padding:8px;border-radius:5px;border:1px solid #444;background:#2a2a2a;color:#fff;box-sizing:border-box}
button{background:#b83227;border:1px solid rgba(255,255,255,0.18);font-weight:bold;margin-top:10px;cursor:pointer;box-shadow:0 3px 0 #111;transition:transform 0.06s,background-color 0.15s,box-shadow 0.06s;-webkit-tap-highlight-color:transparent;user-select:none}
button:active,button.pressed{transform:translateY(3px) scale(0.96);box-shadow:0 0 0 #111,0 0 14px rgba(255,255,255,0.5);border-color:#fff;filter:brightness(1.3)}
button.clicked{background:#2ea043 !important;border-color:#7ee787 !important;box-shadow:0 3px 0 #165923,0 0 12px rgba(46,160,67,0.75) !important}
button.sec{background:#3a6ea5}
.row{display:flex;gap:8px;align-items:flex-end}.row>div{flex:1}

.file-item{display:flex;justify-content:space-between;align-items:center;gap:8px;padding:8px 0;border-bottom:1px solid #333;font-size:13px;word-break:break-all}
.file-btns{display:flex;gap:6px;flex-shrink:0}
.file-btns button{width:auto;margin:0;padding:6px 10px;font-size:12px}
.btn-del{background:#8c2626}
</style></head><body>
<h2>NoanyLag VU-Meter Setup</h2>
<div id="info" style="font-size:13px;color:#aaa;margin-bottom:10px">Загрузка...</div>

<div class="card" style="border-color:#58d68d">
<b style="color:#58d68d">Пульт управления (живой предпросмотр на экране)</b>
<div class="row">
  <div><button class="sec" onclick="sendBtn('mode')">MODE (Стрелки/Дорожки)</button></div>
  <div><button class="sec" onclick="sendBtn('skin')">SKIN (След. скин)</button></div>
</div>
<div class="row">
  <div><button class="sec" onclick="sendBtn('sens')">SENS (Вход)</button></div>
  <div><button class="sec" onclick="sendBtn('bl')">Яркость</button></div>
</div>
<div id="btnstat" style="margin-top:6px;font-size:12px;color:#aaa;text-align:center">Нажмите кнопку для проверки на дисплее</div>
</div>


<div class="card">
<b>1. Настройки железа и входов</b>

<div class="row">
  <div><label>Тип дисплея</label><select id="disp"><option value="0">2x GC9A01A (240x240)</option><option value="1">1x NV3007 (428x142)</option></select></div>
  <div><label>Ориентация</label><select id="flip" onchange="liveGain()"><option value="0">Стандарт (0°)</option><option value="1">Перевёрнуто (180°)</option></select></div>
</div>

<div class="row">
<div><label>I2S разрядность</label><select id="i2s32"><option value="1">32-bit</option><option value="0">16-bit</option></select></div>
<div><label>I2S шкала</label><select id="i2sagc"><option value="0">Точная 0 dBFS</option><option value="1">Автоуровень (АРУ)</option></select></div>
</div>
<div class="row">
<div><label>Внешний диммер (GPIO 3)</label><select id="dim"><option value="0">Аналог 0-3.3В</option><option value="1">Цифровой День/Ночь</option></select></div>
<div><label>Вход Standby (GPIO 13)</label><select id="stby"><option value="1">Активный LOW</option><option value="2">Активный HIGH</option><option value="0">Отключен</option></select></div>
</div>
<label>Активный аудиовход</label>
<select id="inmode" onchange="liveGain()">
  <option value="0">ADC АРУ (Автоуровень)</option>
  <option value="1">ADC LINE (Линейный 0 дБ)</option>
  <option value="2">ADC SPK (Выход усилителя)</option>
  <option value="3">I2S DIG (Цифровой вход)</option>
</select>
<label>Чувствительность входа: <b id="gainlbl" style="color:#f5b041">100% (0.0 дБ)</b></label>
<input type="range" id="gain" min="20" max="800" step="10" value="100" oninput="liveGain()">
<label>Время спада стрелки (Fade Speed): <b id="fadelbl" style="color:#5dade2">280 мс</b></label>
<input type="range" id="fade" min="80" max="800" step="10" value="280" oninput="liveGain()">
<label>Дежурный 1-й сегмент дорожек в тишине</label>
<select id="baridle" onchange="liveGain()">
  <option value="1">Включен (горит 1-й сегмент)</option>
  <option value="0">Выключен (полностью гаснет)</option>
</select>
<div style="margin-top:8px;font-size:12px;color:#aaa">Живой уровень сигнала (калибровка):</div>
<div style="background:#111;border:1px solid #333;border-radius:4px;padding:4px;margin-top:4px">
  <div style="display:flex;align-items:center;gap:6px;margin-bottom:4px">
    <span style="width:14px;font-size:11px">L</span>
    <div style="flex:1;height:10px;background:#222;border-radius:3px;overflow:hidden"><div id="barL" style="height:100%;width:0%;background:linear-gradient(90deg,#2ecc71 0%,#f1c40f 75%,#e74c3c 90%);transition:width 0.08s"></div></div>
  </div>
  <div style="display:flex;align-items:center;gap:6px">
    <span style="width:14px;font-size:11px">R</span>
    <div style="flex:1;height:10px;background:#222;border-radius:3px;overflow:hidden"><div id="barR" style="height:100%;width:0%;background:linear-gradient(90deg,#2ecc71 0%,#f1c40f 75%,#e74c3c 90%);transition:width 0.08s"></div></div>
  </div>
</div>
<button style="background:#238636" onclick="saveCfg()">✔ Применить и сохранить настройки</button>
</div>


<div class="card">
<b>2. Загрузка подложек (.rgb565 LE)</b>
<div style="font-size:11.5px;color:#f5b041;margin-top:3px">Если кнопка выбора файла не нажимается во всплывающем окне Wi-Fi — откройте <b>192.168.4.1</b> в Chrome / Safari.</div>
<label>Папка назначения</label>

<select id="dir">
<option value="/skins/round">/skins/round (240x240 = 115200 байт)</option>
<option value="/skins/stereo">/skins/stereo (428x142 = 121552 байт)</option>
<option value="/skins/bars">/skins/bars (фон дорожек)</option>
</select>
<label>Выберите файл .rgb565 или .cfg</label>
<input type="file" id="finput" accept=".rgb565,.cfg">


<button class="sec" id="upbtn" onclick="uploadSkin()">Загрузить скин</button>
<div id="upstat" style="margin-top:8px;font-size:13px;font-weight:bold;"></div>
</div>


<div class="card">
<b>3. Установленные файлы</b>
<div id="flist"></div>
</div>

<div class="card" id="cfgedit" style="display:none;border-color:#3a6ea5">
<b id="cfgtitle" style="color:#5dade2">Настройка стрелки</b>
<div class="row">
  <div><label>Ось X лев. (cxL)</label><input type="number" id="cxL"></div>
  <div><label>Ось X прав. (cxR)</label><input type="number" id="cxR"></div>
  <div><label>Ось Y (cy)</label><input type="number" id="cy"></div>
</div>
<div class="row">
  <div><label>Радиус колпачка</label><input type="number" step="0.5" id="baseOffset"></div>
  <div><label>Длина стрелки</label><input type="number" step="0.5" id="needleLen"></div>
</div>
<div class="row">
  <div><label>Угол мин. (град)</label><input type="number" step="0.5" id="minAngleDeg"></div>
  <div><label>Угол макс. (град)</label><input type="number" step="0.5" id="maxAngleDeg"></div>
</div>
<div class="row">
  <div><label>Ширина основание</label><input type="number" step="0.05" id="baseHalfW"></div>
  <div><label>Ширина острие</label><input type="number" step="0.05" id="tipHalfW"></div>
  <div><label>Цвет (RGB565 hex)</label><input type="text" id="needleColor" placeholder="0xA000"></div>
</div>
<div style="margin-top:10px;padding-top:8px;border-top:1px solid #333">
  <label>Тест хода стрелки (без звука): <b id="testlbl" style="color:#58d68d">Выкл (живой звук)</b></label>
  <div class="row">
    <div style="flex:3"><input type="range" id="testpos" min="0" max="100" step="1" value="0" oninput="sendTestPos(this.value)"></div>
    <div style="flex:1"><button style="background:#444;margin:0;padding:7px;font-size:12px" onclick="stopTestPos()">Авто</button></div>
  </div>
</div>
<div class="row">
  <div><button class="sec" onclick="saveNeedleCfg()">Сохранить параметры</button></div>
  <div><button style="background:#555" onclick="resetNeedleCfg()">Сбросить</button></div>
</div>
<div id="cfgstat" style="margin-top:6px;font-size:12px;font-weight:bold;"></div>
</div>


<button onclick="saveAndReboot()">Сохранить всё и перезагрузить</button>

<script>
async function loadState(){
  const r = await fetch('/api/state'); const d = await r.json();

  document.getElementById('info').innerText = `LittleFS: занято ${(d.used/1024).toFixed(0)} КБ из ${(d.total/1024).toFixed(0)} КБ`;
  document.getElementById('disp').value = d.disp;
  document.getElementById('flip').value = d.flip ? 1 : 0;
  document.getElementById('i2s32').value = d.i2s32 ? 1 : 0;

  document.getElementById('i2sagc').value = d.i2sagc ? 1 : 0;
  document.getElementById('dim').value = d.dim;
  document.getElementById('stby').value = d.stby;
  document.getElementById('inmode').value = d.inmode;
  document.getElementById('gain').value = Math.round((d.gain || 1.0) * 100);
  document.getElementById('fade').value = d.fade || 280;
  document.getElementById('baridle').value = (d.baridle === false) ? 0 : 1;
  updateGainLabel();

  const fl = document.getElementById('flist'); fl.innerHTML = '';

   d.files.forEach(f=>{
    const isRgb = f.path.endsWith('.rgb565');
    const cfgBtn = isRgb ? `<button class="sec" onclick="openCfg('${f.path}')">Настроить</button>` : '';
    const dlBtn = `<button style="background:#238636" onclick="location.href='/api/download?path='+encodeURIComponent('${f.path}')">Скачать</button>`;
    fl.innerHTML += `<div class="file-item"><span>${f.path} (${f.size} Б)</span><div class="file-btns">${cfgBtn}${dlBtn}<button class="btn-del" onclick="delFile('${f.path}')">Удалить</button></div></div>`;
  });


}
let curSkinPath = '';
async function openCfg(path){
  curSkinPath = path;
  document.getElementById('cfgstat').innerText = '';
  document.getElementById('cfgtitle').innerText = 'Настройка стрелки: ' + path;
  const r = await fetch('/api/getcfg?path=' + encodeURIComponent(path));
  const c = await r.json();
  ['cxL','cxR','cy','baseOffset','needleLen','minAngleDeg','maxAngleDeg','baseHalfW','tipHalfW','needleColor'].forEach(k=>{
    document.getElementById(k).value = c[k];
  });
  document.getElementById('cfgedit').style.display = 'block';
}
async function saveNeedleCfg(){
  const body = {};
  ['cxL','cxR','cy','baseOffset','needleLen','minAngleDeg','maxAngleDeg','baseHalfW','tipHalfW'].forEach(k=>{
    body[k] = parseFloat(document.getElementById(k).value);
  });
  body.needleColor = document.getElementById('needleColor').value;
  const r = await fetch('/api/savecfg?path=' + encodeURIComponent(curSkinPath), {
    method: 'POST', headers: {'Content-Type':'application/json'}, body: JSON.stringify(body)
  });
  const st = document.getElementById('cfgstat');
  st.style.color = '#58d68d'; st.innerText = '✔ ' + await r.text();
}
async function resetNeedleCfg(){
  const r = await fetch('/api/savecfg?reset=1&path=' + encodeURIComponent(curSkinPath), {method:'POST'});
  const st = document.getElementById('cfgstat');
  st.style.color = '#f5b041'; st.innerText = await r.text();
  openCfg(curSkinPath);
}
let testTimer = null;
function sendTestPos(val){
  document.getElementById('testlbl').innerText = val + '%';
  clearTimeout(testTimer);
  testTimer = setTimeout(()=>{
    fetch('/api/testneedle?val=' + val);
  }, 30);
}
function stopTestPos(){
  document.getElementById('testlbl').innerText = 'Выкл (живой звук)';
  fetch('/api/testneedle?val=-1');
}


function updateGainLabel(){
  const pct = parseInt(document.getElementById('gain').value, 10);
  const db = (20 * Math.log10(pct / 100)).toFixed(1);
  document.getElementById('gainlbl').innerText = `${pct}% (${db >= 0 ? '+' + db : db} дБ)`;
  document.getElementById('fadelbl').innerText = document.getElementById('fade').value + ' мс';
}
let gainTimer = null;
function liveGain(){
  updateGainLabel();
  clearTimeout(gainTimer);
  gainTimer = setTimeout(()=>{
    const g = (parseInt(document.getElementById('gain').value, 10) / 100).toFixed(2);
    const m = document.getElementById('inmode').value;
    const f = document.getElementById('fade').value;
    const bi = document.getElementById('baridle').value;
    const fl = document.getElementById('flip').value;
    fetch(`/api/live?gain=${g}&inmode=${m}&fade=${f}&baridle=${bi}&flip=${fl}`);
  }, 60);
}
async function saveCfg(silent = false){
  const p = new URLSearchParams({
    disp: document.getElementById('disp').value,
    flip: document.getElementById('flip').value,
    i2s32: document.getElementById('i2s32').value,
    i2sagc: document.getElementById('i2sagc').value,
    dim: document.getElementById('dim').value,
    stby: document.getElementById('stby').value,
    inmode: document.getElementById('inmode').value,
    gain: (parseInt(document.getElementById('gain').value, 10) / 100).toFixed(2),
    fade: document.getElementById('fade').value,
    baridle: document.getElementById('baridle').value
  });

  await fetch('/api/save?' + p.toString());
  if (!silent) alert('Настройки сохранены в память!');
}
async function saveAndReboot(){
  await saveCfg(true);
  await fetch('/reboot');
  alert('Все настройки сохранены. Перезагрузка...');
}

let isUploading = false;
setInterval(async ()=>{
  if (isUploading) return;
  try{
    const r = await fetch('/api/lvl');
    const v = await r.json();
    document.getElementById('barL').style.width = Math.min(100, Math.round(v.l * 100)) + '%';
    document.getElementById('barR').style.width = Math.min(100, Math.round(v.r * 100)) + '%';
  }catch(e){}
}, 450);

function uploadSkin(){
  const inp = document.getElementById('finput');
  const st = document.getElementById('upstat');
  const btn = document.getElementById('upbtn');
  if(!inp.files.length){ st.style.color='#f5b041'; st.innerText='Сначала выберите файл .rgb565!'; return; }

  const file = inp.files[0];
  const dir = document.getElementById('dir').value;
  const fd = new FormData();
  fd.append('dir', dir);
  fd.append('file', file, file.name);

  isUploading = true;
  btn.disabled = true;
  st.style.color = '#5dade2';
  st.innerText = 'Загрузка... 0%';

  const xhr = new XMLHttpRequest();
  xhr.open('POST', '/api/upload?dir=' + encodeURIComponent(dir), true);
  xhr.setRequestHeader('X-Target-Dir', dir);



  xhr.upload.onprogress = (e) => {
    if(e.lengthComputable){
      const pct = Math.round((e.loaded / e.total) * 100);
      st.innerText = `Загрузка... ${pct}% (${e.loaded} Б)`;
    }
  };

  xhr.onload = () => {
    isUploading = false;
    btn.disabled = false;
    if(xhr.status === 200){
      st.style.color = '#58d68d';
      st.innerText = '✔ ' + xhr.responseText;
      inp.value = '';
    } else {
      st.style.color = '#ec7063';
      st.innerText = '✖ ' + xhr.responseText;
    }
    loadState();
  };

  xhr.onerror = () => {
    isUploading = false;
    btn.disabled = false;
    st.style.color = '#ec7063';
    st.innerText = '✖ Ошибка соединения с платой';
  };

  xhr.send(fd);
}


async function sendBtn(cmd){
  const r = await fetch('/api/btn?cmd=' + cmd);
  document.getElementById('btnstat').innerText = await r.text();
  loadState();
}
async function delFile(path){
  await fetch('/api/delete?path=' + encodeURIComponent(path));
  loadState();
}
document.addEventListener('pointerdown', e => {
  const b = e.target.closest('button');
  if(!b) return;
  b.classList.add('pressed', 'clicked');
  if(navigator.vibrate) navigator.vibrate(25);
  setTimeout(() => b.classList.remove('pressed'), 140);
  setTimeout(() => b.classList.remove('clicked'), 450);
});
loadState();

</script></body></html>
)rawliteral";

void appendFilesStr(const char* dirPath, String& out, bool& first) {

  File dir = LittleFS.open(dirPath);
  if (!dir || !dir.isDirectory()) return;
  File f = dir.openNextFile();
  while (f) {
    if (!f.isDirectory()) {
      String p = String(f.name());
      if (p.endsWith(".rgb565") || p.endsWith(".cfg")) {
        if (!p.startsWith("/")) p = String(dirPath) + "/" + p;

        if (!first) out += ",";
        first = false;
        out += "{\"path\":\"" + p + "\",\"size\":" + String(f.size()) + "}";
      }
    }
    f = dir.openNextFile();
  }
}
} // namespace


void startWebSetupPortal() {
  WiFi.disconnect(true);
  delay(100);
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  if (strlen(OPT_WIFI_AP_PASS) >= 8) {
    WiFi.softAP(OPT_WIFI_AP_SSID, OPT_WIFI_AP_PASS);
  } else {
    WiFi.softAP(OPT_WIFI_AP_SSID);
  }
  delay(100);



  g_display.fillScreen(0x0000);
  g_display.setBrightnessImmediate(220);
  Adafruit_GFX* gfx = g_display.getGfx(0);
  if (gfx) {
    gfx->setFont();
    gfx->setTextSize(2);
    gfx->setTextColor(0xFEA0);
    gfx->setCursor(20, 32);
    gfx->println("Wi-Fi Setup:");
    gfx->setTextColor(0xFFFF);
    gfx->setCursor(20, 62);
    gfx->println(OPT_WIFI_AP_SSID);
    gfx->setCursor(20, 92);

    gfx->println("192.168.4.1");
  }
  if (!LittleFS.begin(true)) {
    LittleFS.format();
    LittleFS.begin(true);
  }
  LittleFS.mkdir("/skins");
  LittleFS.mkdir("/skins/round");
  LittleFS.mkdir("/skins/stereo");
  LittleFS.mkdir("/skins/bars");

  g_audio.begin();
  g_renderer.begin();

  WiFi.setSleep(false);
  server.on("/", HTTP_GET, []() {
    server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
  });

  server.on("/api/state", HTTP_GET, []() {
    String out = "{";
    out += "\"used\":" + String(LittleFS.usedBytes()) + ",";
    out += "\"total\":" + String(LittleFS.totalBytes()) + ",";
    out += "\"disp\":" + String(g_settings.displayType) + ",";
    out += "\"flip\":" + String(g_settings.screenFlip180 ? 1 : 0) + ",";
    out += "\"i2s32\":" + String(g_settings.i2s32Bit ? 1 : 0) + ",";
    out += "\"i2sagc\":" + String(g_settings.i2sUseAgc ? 1 : 0) + ",";
    out += "\"dim\":" + String(g_settings.extDimType) + ",";
    out += "\"stby\":" + String(g_settings.stbyPolarity) + ",";
    out += "\"inmode\":" + String(g_settings.inputMode) + ",";
    out += "\"gain\":" + String(g_settings.gainTrim, 2) + ",";
    out += "\"fade\":" + String(g_settings.fadeSpeedMs) + ",";
    out += "\"baridle\":" + String(g_settings.barIdleDot ? "true" : "false") + ",";
    out += "\"files\":[";
    bool first = true;
    appendFilesStr("/skins/round", out, first);
    appendFilesStr("/skins/stereo", out, first);
    appendFilesStr("/skins/bars", out, first);
    out += "]}";
    server.send(200, "application/json", out);
  });

  server.on("/api/save", HTTP_GET, []() {
    if (server.hasArg("disp"))   g_settings.displayType  = server.arg("disp").toInt();
    if (server.hasArg("i2s32"))  g_settings.i2s32Bit     = server.arg("i2s32").toInt() != 0;
    if (server.hasArg("i2sagc")) g_settings.i2sUseAgc    = server.arg("i2sagc").toInt() != 0;
    if (server.hasArg("dim"))    g_settings.extDimType   = server.arg("dim").toInt();
    if (server.hasArg("stby"))   g_settings.stbyPolarity = server.arg("stby").toInt();
    if (server.hasArg("inmode")) {
      g_settings.inputMode = server.arg("inmode").toInt();
      g_audio.setMode(static_cast<InputSourceMode>(g_settings.inputMode));
    }
   if (server.hasArg("gain"))    g_settings.gainTrim     = constrain(server.arg("gain").toFloat(), 0.2f, 8.0f);
    if (server.hasArg("fade"))    g_settings.fadeSpeedMs  = constrain(server.arg("fade").toInt(), 80, 800);
    if (server.hasArg("baridle")) g_settings.barIdleDot   = server.arg("baridle").toInt() != 0;
    if (server.hasArg("flip")) {
      g_settings.screenFlip180 = server.arg("flip").toInt() != 0;
      g_display.applyRotation();
    }
    saveSettings();
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/live", HTTP_GET, []() {
    if (server.hasArg("gain"))    g_settings.gainTrim     = constrain(server.arg("gain").toFloat(), 0.2f, 8.0f);
    if (server.hasArg("fade"))    g_settings.fadeSpeedMs  = constrain(server.arg("fade").toInt(), 80, 800);
    if (server.hasArg("baridle")) g_settings.barIdleDot   = server.arg("baridle").toInt() != 0;
    if (server.hasArg("flip")) {
      bool nf = server.arg("flip").toInt() != 0;
      if (nf != g_settings.screenFlip180) {
        g_settings.screenFlip180 = nf;
        g_display.applyRotation();
        g_renderer.applyCurrentMode();
      }
    }

    if (server.hasArg("inmode")) {


      uint8_t m = server.arg("inmode").toInt();
      if (m != g_settings.inputMode) {
        g_settings.inputMode = m;
        g_audio.setMode(static_cast<InputSourceMode>(m));
      }
    }
    server.send(200, "text/plain", "OK");
  });

  server.on("/api/lvl", HTTP_GET, []() {
    String out = "{\"l\":" + String(g_audio.levelL(), 3) + ",\"r\":" + String(g_audio.levelR(), 3) + "}";
    server.send(200, "application/json", out);
  });


  server.on("/api/delete", HTTP_GET, []() {
    if (server.hasArg("path")) {
      String p = server.arg("path");
      LittleFS.remove(p);
      p.replace(".rgb565", ".cfg");
      LittleFS.remove(p);
    }
    server.send(200, "text/plain", "Deleted");
  });

  server.on("/api/download", HTTP_GET, []() {
    if (!server.hasArg("path")) {
      server.send(400, "text/plain", "Missing path");
      return;
    }
    String p = server.arg("path");
    if (!LittleFS.exists(p)) {
      server.send(404, "text/plain", "File not found");
      return;
    }
    File f = LittleFS.open(p, "r");
    String fname = p;
    int slash = fname.lastIndexOf('/');
    if (slash >= 0) fname = fname.substring(slash + 1);
    server.sendHeader("Content-Disposition", "attachment; filename=\"" + fname + "\"");
    server.streamFile(f, "application/octet-stream");
    f.close();
  });


  server.on("/api/getcfg", HTTP_GET, []() {
    String rgbPath = server.arg("path");
    const bool isStereo = rgbPath.startsWith("/skins/stereo");
    String cfgPath = rgbPath;
    cfgPath.replace(".rgb565", ".cfg");

    JsonDocument doc;
    doc["cxL"]         = isStereo ? 110 : 120;
    doc["cxR"]         = isStereo ? 315 : 120;
    doc["cy"]          = isStereo ? 140 : 195;
    doc["baseOffset"]  = isStereo ? 32.0f : 5.0f;
    doc["needleLen"]   = isStereo ? 112.0f : 140.0f;
    doc["minAngleDeg"] = isStereo ? -130.5f : -131.0f;
    doc["maxAngleDeg"] = isStereo ? -49.5f : -49.0f;
    doc["baseHalfW"]   = isStereo ? 1.35f : 1.85f;
    doc["tipHalfW"]    = isStereo ? 0.55f : 0.85f;
    doc["needleColor"] = isStereo ? "0xA000" : "0x8800";

    File f = LittleFS.open(cfgPath, "r");
    if (f) {
      JsonDocument saved;
      if (deserializeJson(saved, f) == DeserializationError::Ok) {
        for (JsonPair kv : saved.as<JsonObject>()) {
          doc[kv.key()] = kv.value();
        }
      }
      f.close();
    }
    String out;
    serializeJson(doc, out);
    server.send(200, "application/json", out);
  });

  server.on("/api/savecfg", HTTP_POST, []() {
    String rgbPath = server.arg("path");
    String cfgPath = rgbPath;
    cfgPath.replace(".rgb565", ".cfg");
    if (server.hasArg("reset")) {
      LittleFS.remove(cfgPath);
      server.send(200, "text/plain", "Сброшено на стандартные параметры");
      return;
    }
    File f = LittleFS.open(cfgPath, "w");
    if (!f) {
      server.send(500, "text/plain", "Ошибка записи .cfg в LittleFS");
      return;
    }
    f.print(server.arg("plain"));
    f.close();
    g_renderer.applyCurrentMode(); // Сразу перерисовываем стрелку с новыми координатами на экране!
    server.send(200, "text/plain", "Параметры стрелки сохранены!");
  });

  static size_t lastUploadedBytes = 0;
  static String lastUploadErr;
  static bool isCfgUpload = false;

  server.on("/api/upload", HTTP_POST, []() {

    if (uploadOk) {
      server.send(200, "text/plain", "Файл успешно загружен (" + String(lastUploadedBytes) + " Б)!");
    } else {
      server.send(400, "text/plain", lastUploadErr);
    }
  }, []() {
    HTTPUpload& up = server.upload();
    if (up.status == UPLOAD_FILE_START) {
      uploadOk = false;
      lastUploadedBytes = 0;
      if (server.hasHeader("X-Target-Dir")) uploadTargetDir = server.header("X-Target-Dir");
      else if (server.hasArg("dir"))        uploadTargetDir = server.arg("dir");
      else                                  uploadTargetDir = "/skins/stereo";

      if (uploadTargetDir != "/skins/round" && uploadTargetDir != "/skins/stereo" && uploadTargetDir != "/skins/bars") {
        uploadTargetDir = "/skins/stereo";
      }

      String fname = up.filename;
      int slash = fname.lastIndexOf('/');
      if (slash >= 0) fname = fname.substring(slash + 1);
      int colon = fname.lastIndexOf(':');
      if (colon >= 0) fname = fname.substring(colon + 1);


      isCfgUpload = fname.endsWith(".cfg");
      if (!fname.endsWith(".rgb565") && !isCfgUpload) {
        lastUploadErr = "Ошибка: нужен файл .rgb565 или .cfg";
        return;
      }

      expectedUploadSize = isCfgUpload ? 0 : ((uploadTargetDir == "/skins/round") ? ROUND_BYTES : STEREO_BYTES);
      String fullPath = uploadTargetDir + "/" + fname;
      uploadFile = LittleFS.open(fullPath, "w");
      if (!uploadFile) lastUploadErr = "Ошибка открытия файла в LittleFS";
    } else if (up.status == UPLOAD_FILE_WRITE) {
      if (uploadFile) {
        lastUploadedBytes += uploadFile.write(up.buf, up.currentSize);
      }
    } else if (up.status == UPLOAD_FILE_END) {
      if (uploadFile) {
        uploadFile.close();

        if ((isCfgUpload && lastUploadedBytes > 0 && lastUploadedBytes <= 4096) ||
            (!isCfgUpload && (lastUploadedBytes == expectedUploadSize || (uploadTargetDir == "/skins/bars" && lastUploadedBytes > 0)))) {
          uploadOk = true;
          if (isCfgUpload) g_renderer.applyCurrentMode();
        } else {
          LittleFS.remove(uploadTargetDir + "/" + up.filename);
          lastUploadErr = "Неверный размер: получено " + String(lastUploadedBytes) +
                          " Б, нужно " + String(expectedUploadSize) + " Б";
        }
      }
    } else if (up.status == UPLOAD_FILE_ABORTED) {
      if (uploadFile) {
        uploadFile.close();
        LittleFS.remove(uploadTargetDir + "/" + up.filename);
      }
      lastUploadErr = "Загрузка прервана (обрыв соединения)";
    }
  });



  server.on("/api/btn", HTTP_GET, []() {
    String cmd = server.arg("cmd");
    String msg = "OK";
          if (cmd == "mode") {
        g_settings.viewMode = (g_settings.viewMode + 1) % VIEW_MODE_COUNT;
        g_renderer.scanSkins();
        g_renderer.applyCurrentMode();
        const char* modeNames[] = {"Стрелки", "Дорожки", "Магический глаз", "Спектроанализатор"};
        msg = String("Режим: ") + modeNames[g_settings.viewMode];
      }

	else if (cmd == "skin") {
      g_renderer.scanSkins();
      g_renderer.nextSkin();
      msg = "Переключён следующий скин";
    } else if (cmd == "sens") {
      g_settings.inputMode = (g_settings.inputMode + 1) % IN_MODE_COUNT;
      g_audio.setMode(static_cast<InputSourceMode>(g_settings.inputMode));
      const char* names[] = {"ADC АРУ", "ADC LINE", "ADC SPK", "I2S DIG"};
      msg = String("Вход: ") + names[g_settings.inputMode];
    } else if (cmd == "bl") {
      g_settings.brightnessMode = (g_settings.brightnessMode + 1) % BL_MODE_COUNT;
      const uint8_t pwms[] = {255, 150, 64, 200};
      g_display.setBrightnessImmediate(pwms[g_settings.brightnessMode]);
      const char* blNames[] = {"100%", "60%", "25%", "EXT (Внешняя)"};
      msg = String("Яркость: ") + blNames[g_settings.brightnessMode];
    }
    saveSettings();
    server.send(200, "text/plain", msg);
  });

  server.on("/reboot", HTTP_GET, []() {
    server.send(200, "text/plain", "Rebooting");
    delay(300);
    ESP.restart();
  });

  static float testNeedleVal = -1.0f; // < 0 = живой звук, 0.0..1.0 = ручной тест положения

  server.on("/api/testneedle", HTTP_GET, []() {
    if (server.hasArg("val")) {
      const float v = server.arg("val").toFloat();
      testNeedleVal = (v < 0.0f) ? -1.0f : constrain(v / 100.0f, 0.0f, 1.0f);
    }
    server.send(200, "text/plain", "OK");
  });

  const char* headerKeys[] = {"X-Target-Dir"};
  server.collectHeaders(headerKeys, 1);
  server.begin();


    // Ждём отпускания кнопки входа перед опросом выхода
    while (digitalRead(PIN_BTN_WIFI) == LOW) {
      delay(10);
    }
    delay(50);

    uint32_t lastPreviewMs = 0;
    uint32_t btnLowStart = 0;
    bool clientConnected = false;

    while (true) {
      server.handleClient();
      g_audio.update();

      // Повторное короткое нажатие GPIO 18 -> выход из точки доступа и полное отключение Wi-Fi
      if (digitalRead(PIN_BTN_WIFI) == LOW) {
        if (btnLowStart == 0) btnLowStart = millis();
        else if (millis() - btnLowStart >= 50) {
          while (digitalRead(PIN_BTN_WIFI) == LOW) delay(10); // Ждём отпускания
          testNeedleVal = -1.0f;
          server.stop();
          WiFi.softAPdisconnect(true);
          WiFi.mode(WIFI_OFF);
          saveSettings();
          g_renderer.scanSkins();
          g_renderer.applyCurrentMode();
          return;
        }
      } else {
        btnLowStart = 0;
      }

      if (!clientConnected && WiFi.softAPgetStationNum() > 0) {
        clientConnected = true;
        g_renderer.applyCurrentMode();
      }

      // Не нагружаем SPI отрисовкой, пока идёт загрузка файла по Wi-Fi
      if (clientConnected && !uploadFile && (millis() - lastPreviewMs >= 50)) {
        lastPreviewMs = millis();
        if (testNeedleVal >= 0.0f) {
          g_renderer.render(testNeedleVal, testNeedleVal, testNeedleVal, testNeedleVal);
        } else {
          g_renderer.render(g_audio.levelL(), g_audio.levelR(), g_audio.peakL(), g_audio.peakR());
        }
      }
      delay(2);
    }
}

