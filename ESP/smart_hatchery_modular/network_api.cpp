#include "network_api.h"
#include "app_state.h"
#include "actuators.h"
#include "button_menu.h"
#include "fuzzy_control.h"
#include "oled_ui.h"
#include "time_nvs.h"
#include <WiFi.h>
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <stdio.h>
#include <string.h>

static WiFiClient mqttTransport;
static PubSubClient mqttClient(mqttTransport);
static char mqttTelemetryTopic[96];
static char mqttResponseTopic[96];
static volatile bool mqttResponseReceived = false;

static void setMQTTResult(bool connected, const String& body, int resultCode) {
  if (netBox.mutex == NULL) return;
  if (xSemaphoreTake(netBox.mutex, portMAX_DELAY) != pdTRUE) return;
  if (!connected && netBox.resultReady && netBox.resultConnected) {
    netBox.inFlight = false;
    xSemaphoreGive(netBox.mutex);
    return;
  }
  netBox.inFlight = false;
  netBox.resultConnected = connected;
  netBox.resultBody = body;
  netBox.resultCode = resultCode;
  netBox.resultReady = true;
  xSemaphoreGive(netBox.mutex);
}

static void handleMQTTMessage(char* topic, byte* payload, unsigned int length) {
  if (strcmp(topic, mqttResponseTopic) != 0) return;
  String body;
  body.reserve(length + 1);
  body.concat(reinterpret_cast<const char*>(payload), length);
  mqttResponseReceived = true;
  setMQTTResult(true, body, 200);
}

bool applyNewWifiWithRollback(const String& newSsid, const String& newPassword);
void processIncomingCommand(JsonVariantConst cmdObj);
void processIncomingSettings(JsonVariantConst settingsObj);

void beepWifiConnected() {
  if (isAlarmConditionActive() || state.buzzerMuted) return;
  triggerBuzzerCue(BZ_CUE_WIFI);
}

const char PORTAL_HTML[] PROGMEM =
  "<!doctype html>\n"
  "<html lang='id'>\n"
  "<head>\n"
  "<meta charset='utf-8'>\n"
  "<meta name='viewport' content='width=device-width,initial-scale=1'>\n"
  "<title>Setup Wi-Fi Smart Hatchery</title>\n"
  "<style>\n"
  "  body{margin:0;padding:16px;background:#0b0705;color:#f8f1ea;font-family:system-ui,-apple-system,sans-serif;line-height:1.45}\n"
  "  .card{max-width:440px;margin:0 auto;background:#16100c;border:1px solid #3b2819;border-radius:16px;padding:18px}\n"
  "  h1{margin:0 0 4px;font-size:20px;color:#f0a040}\n"
  "  p.sub{margin:0 0 14px;font-size:13px;color:#bcab9c}\n"
  "  label{display:block;font-size:13px;font-weight:600;margin:12px 0 4px}\n"
  "  input{width:100%;box-sizing:border-box;padding:10px 12px;border-radius:10px;border:1px solid #573b27;background:#0e0907;color:#f8f1ea;font-size:15px}\n"
  "  .btn{width:100%;margin-top:14px;padding:11px;border:0;border-radius:10px;background:#f08040;color:#1a0d06;font-weight:700;font-size:15px;cursor:pointer}\n"
  "  .btn2{width:100%;margin:4px 0 10px;padding:9px;border:1px solid #573b27;border-radius:10px;background:#201610;color:#f8f1ea;font-size:14px;cursor:pointer}\n"
  "  .list{max-height:180px;overflow-y:auto;margin-bottom:8px;border:1px solid #3b2819;border-radius:10px;display:none}\n"
  "  .item{display:flex;justify-content:space-between;padding:9px 12px;border-bottom:1px solid #2b1d12;cursor:pointer;font-size:14px}\n"
  "  .item:last-child{border-bottom:0}\n"
  "  .item:hover{background:#261911}\n"
  "  .rssi{color:#f0a040;font-size:12px}\n"
  "  .row{display:flex;align-items:center;gap:6px;margin-top:6px;font-size:13px;color:#bcab9c}\n"
  "  .row input{width:auto}\n"
  "  details{margin-top:14px;border-top:1px solid #3b2819;padding-top:10px}\n"
  "  summary{cursor:pointer;font-size:13px;color:#f0a040;font-weight:600}\n"
  "  #status{margin-top:14px;padding:10px 12px;border-radius:10px;font-size:14px;display:none}\n"
  "  .info{display:block!important;background:#261a10;border:1px solid #8a5629;color:#fcd34d}\n"
  "  .ok{display:block!important;background:#0f291a;border:1px solid #2e7d4f;color:#86efac}\n"
  "  .err{display:block!important;background:#2b1111;border:1px solid #8c2f2f;color:#fca5a5}\n"
  "  .presets{display:flex;flex-wrap:wrap;gap:6px;margin:6px 0 8px}\n"
  "  .pbtn{flex:1 1 auto;padding:7px 8px;border:1px solid #573b27;border-radius:8px;background:#201610;color:#f8f1ea;font-size:12px;cursor:pointer}\n"
  "  .pbtn:hover{border-color:#f0a040;color:#f0a040}\n"
  "</style>\n"
  "</head>\n"
  "<body>\n"
  "<div class='card'>\n"
  "  <h1>Smart Hatchery Wi-Fi</h1>\n"
  "  <p class='sub'>Pilih jaringan Wi-Fi 2.4 GHz agar alat inkubator dapat mengirim data ke server.</p>\n"
  "  <button type='button' class='btn2' id='scanBtn' onclick='scanWifi()'>Scan Wi-Fi Sekitar</button>\n"
  "  <div id='netList' class='list'></div>\n"
  "  <form id='f' onsubmit='return submitForm(event)'>\n"
  "    <label for='ssid'>Nama Wi-Fi (SSID)</label>\n"
  "    <input id='ssid' name='ssid' maxlength='32' required placeholder='Klik hasil scan atau ketik manual'>\n"
  "    <label for='pass'>Kata Sandi Wi-Fi</label>\n"
  "    <input id='pass' name='pass' type='password' maxlength='63' placeholder='Minimal 8 karakter (kosong jika terbuka)'>\n"
  "    <div class='row'><input type='checkbox' id='show' onchange=\"pass.type=this.checked?'text':'password'\"><label for='show' style='margin:0;font-weight:400'>Tampilkan kata sandi</label></div>\n"
  "    <details>\n"
  "      <summary>Pengaturan REST Lama (Opsional)</summary>\n"
  "      <label for='burl'>URL Backend REST (kompatibilitas)</label>\n"
  "      <div id='presetBox' class='presets'></div>\n"
  "      <input id='burl' name='backend_url' placeholder='https://.../api/device/telemetry'>\n"
  "      <label for='akey'>Device API Key / password MQTT ESP32</label>\n"
  "      <input id='akey' name='api_key' placeholder='Token rahasia alat'>\n"
  "      <small>Host MQTT diatur melalui MQTT_BROKER_HOST pada firmware.</small>\n"
  "    </details>\n"
  "    <button type='submit' class='btn' id='subBtn'>Simpan & Hubungkan</button>\n"
  "  </form>\n"
  "  <div id='status'></div>\n"
  "</div>\n"
  "<script>\n"
  "const st = document.getElementById('status');\n"
  "let pollTimer = null;\n"
  "fetch('/config').then(r=>r.json()).then(c=>{\n"
  "  if(c.ssid) document.getElementById('ssid').value = c.ssid;\n"
  "  if(c.backend_url) document.getElementById('burl').value = c.backend_url;\n"
  "  if(c.api_key) document.getElementById('akey').value = c.api_key;\n"
  "  if(c.presets && c.presets.length){\n"
  "    const pb = document.getElementById('presetBox');\n"
  "    pb.innerHTML = '';\n"
  "    c.presets.forEach(p=>{\n"
  "      const b = document.createElement('button');\n"
  "      b.type = 'button';\n"
  "      b.className = 'pbtn';\n"
  "      b.textContent = p.label;\n"
  "      b.onclick = ()=>{ document.getElementById('burl').value = p.url; };\n"
  "      pb.appendChild(b);\n"
  "    });\n"
  "  }\n"
  "}).catch(()=>{});\n"
  "const setSt = (cls, msg) => { st.className = cls; st.textContent = msg; };\n"
  "const scanWifi = async () => {\n"
  "  const btn = document.getElementById('scanBtn');\n"
  "  const box = document.getElementById('netList');\n"
  "  btn.disabled = true; btn.textContent = 'Memindai Wi-Fi...';\n"
  "  try{\n"
  "    const res = await fetch('/scan');\n"
  "    const nets = await res.json();\n"
  "    box.innerHTML = '';\n"
  "    if(!nets.length){\n"
  "      box.innerHTML = '<div class=\"item\">Tidak ada jaringan 2.4 GHz ditemukan</div>';\n"
  "    } else {\n"
  "      nets.forEach(n=>{\n"
  "        const d = document.createElement('div');\n"
  "        d.className = 'item';\n"
  "        d.innerHTML = '<span>'+n.ssid.replace(/</g,'&lt;')+(n.open?' (Terbuka)':'')+'</span><span class=\"rssi\">'+n.rssi+' dBm</span>';\n"
  "        d.onclick = ()=>{ document.getElementById('ssid').value = n.ssid; document.getElementById('pass').focus(); };\n"
  "        box.appendChild(d);\n"
  "      });\n"
  "    }\n"
  "    box.style.display = 'block';\n"
  "  } catch(e){ setSt('err','Gagal memindai Wi-Fi'); }\n"
  "  btn.disabled = false; btn.textContent = 'Scan Wi-Fi Sekitar';\n"
  "};\n"
  "const submitForm = async (e) => {\n"
  "  e.preventDefault();\n"
  "  const btn = document.getElementById('subBtn');\n"
  "  const body = new URLSearchParams(new FormData(document.getElementById('f')));\n"
  "  btn.disabled = true;\n"
  "  setSt('info','Menghubungkan ke Wi-Fi... Lihat layar OLED ESP32.');\n"
  "  try{\n"
  "    const res = await fetch('/connect',{method:'POST',body});\n"
  "    const d = await res.json();\n"
  "    if(!d.ok){ setSt('err', d.message || 'Input tidak valid'); btn.disabled = false; return false; }\n"
  "    if(pollTimer) clearInterval(pollTimer);\n"
  "    pollTimer = setInterval(async ()=>{\n"
  "      try{\n"
  "        const s = await (await fetch('/status')).json();\n"
  "        if(s.status === 'connected'){\n"
  "          clearInterval(pollTimer);\n"
  "          setSt('ok', s.message + ' Hotspot akan mati otomatis dalam 5 detik.');\n"
  "          btn.disabled = false;\n"
  "        } else if(s.status === 'failed'){\n"
  "          clearInterval(pollTimer);\n"
  "          setSt('err', s.message || 'Gagal terhubung. Silakan coba lagi.');\n"
  "          btn.disabled = false;\n"
  "        }\n"
  "      } catch(_){}\n"
  "    }, 1000);\n"
  "  } catch(err){ setSt('err','Gagal mengirim pengaturan'); btn.disabled = false; }\n"
  "  return false;\n"
  "};\n"
  "</script>\n"
  "</body>\n"
  "</html>\n";

void registerPortalRoutes() {
  if (portalRoutesRegistered) return;
  portalRoutesRegistered = true;

  portalServer.on("/", HTTP_GET, []() {
    portalServer.sendHeader("Cache-Control", "no-store");
    portalServer.send_P(200, "text/html", PORTAL_HTML);
  });

  portalServer.on("/config", HTTP_GET, []() {
    JsonDocument doc;
    doc["ssid"]        = state.wifiSsid;
    doc["backend_url"] = state.backendUrl;
    doc["api_key"]     = state.deviceApiKey;
    JsonArray presets  = doc["presets"].to<JsonArray>();
    JsonObject p1 = presets.add<JsonObject>();
    p1["label"] = "Domain Web (Utama)";
    p1["url"]   = BACKEND_DOMAIN_URL;
    JsonObject p2 = presets.add<JsonObject>();
    p2["label"] = "Jembatan Laptop";
    p2["url"]   = BACKEND_FALLBACK_URL;
    JsonObject p3 = presets.add<JsonObject>();
    p3["label"] = "VPS Tailscale";
    p3["url"]   = BACKEND_TELEMETRY_URL;
    String out;
    serializeJson(doc, out);
    portalServer.send(200, "application/json", out);
  });

  portalServer.on("/scan", HTTP_GET, []() {
    int n = WiFi.scanNetworks();
    struct NetItem {
      String ssid;
      int    rssi;
      bool   open;
    };
    NetItem items[12];
    int count = 0;

    for (int i = 0; i < n; i++) {
      String s = WiFi.SSID(i);
      if (s.isEmpty()) continue;
      int r = WiFi.RSSI(i);
      bool isOpen = (WiFi.encryptionType(i) == WIFI_AUTH_OPEN);

      int existing = -1;
      for (int k = 0; k < count; k++) {
        if (items[k].ssid == s) { existing = k; break; }
      }
      if (existing >= 0) {
        if (r > items[existing].rssi) {
          items[existing].rssi = r;
          items[existing].open = isOpen;
        }
      } else if (count < 12) {
        items[count++] = { s, r, isOpen };
      }
    }
    WiFi.scanDelete();

    // Urutkan dari sinyal terkuat (RSSI terbesar)
    for (int i = 0; i < count - 1; i++) {
      for (int j = i + 1; j < count; j++) {
        if (items[j].rssi > items[i].rssi) {
          NetItem tmp = items[i];
          items[i] = items[j];
          items[j] = tmp;
        }
      }
    }

    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (int i = 0; i < count; i++) {
      JsonObject obj = arr.add<JsonObject>();
      obj["ssid"] = items[i].ssid;
      obj["rssi"] = items[i].rssi;
      obj["open"] = items[i].open;
    }
    String out;
    serializeJson(doc, out);
    portalServer.send(200, "application/json", out);
  });

  portalServer.on("/connect", HTTP_POST, []() {
    String ssid   = portalServer.arg("ssid");
    String pass   = portalServer.arg("pass");
    String bUrl   = portalServer.arg("backend_url");
    String apiKey = portalServer.arg("api_key");
    ssid.trim();
    bUrl.trim();
    apiKey.trim();

    if (ssid.length() < 1 || ssid.length() > 32) {
      portalServer.send(400, "application/json", "{\"ok\":false,\"message\":\"Nama Wi-Fi (SSID) wajib 1-32 karakter.\"}");
      return;
    }
    if (pass.length() > 0 && (pass.length() < 8 || pass.length() > 63)) {
      portalServer.send(400, "application/json", "{\"ok\":false,\"message\":\"Kata sandi Wi-Fi wajib 8-63 karakter (atau kosong jika terbuka).\"}");
      return;
    }
    if (!bUrl.isEmpty() && !bUrl.startsWith("http://") && !bUrl.startsWith("https://")) {
      portalServer.send(400, "application/json", "{\"ok\":false,\"message\":\"URL server harus diawali http:// atau https://.\"}");
      return;
    }

    pendingWifiSsid    = ssid;
    pendingWifiPass    = pass;
    pendingBackendUrl  = bUrl;
    pendingApiKey      = apiKey;
    portalConnecting   = true;
    portalShutdownPending = false;
    wifiConnectStartMs = millis();
    portalStatusText   = "connecting";
    portalStatusMsg    = "Sedang menyambung ke '" + ssid + "'...";
    wifiUiPhase        = WIFI_UI_CONNECTING;
    wifiAnimStartMs    = millis();
    wifiAnimFrame      = 0;

    WiFi.disconnect(false);
    WiFi.begin(pendingWifiSsid.c_str(), pendingWifiPass.c_str());

    portalServer.send(200, "application/json", "{\"ok\":true,\"status\":\"connecting\"}");
  });

  portalServer.on("/status", HTTP_GET, []() {
    JsonDocument doc;
    doc["status"]  = portalStatusText;
    doc["ssid"]    = connectedSsidDisplay;
    doc["ip"]      = connectedIpDisplay;
    doc["message"] = portalStatusMsg;
    String out;
    serializeJson(doc, out);
    portalServer.send(200, "application/json", out);
  });

  portalServer.onNotFound([]() {
    portalServer.sendHeader("Location", String("http://") + AP_LOCAL_IP.toString() + "/", true);
    portalServer.send(302, "text/plain", "");
  });
}

void startWifiPortal() {
  if (portalActive) return;

  WiFi.disconnect(false);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(AP_LOCAL_IP, AP_GATEWAY_IP, AP_SUBNET_MASK);
  WiFi.softAP(AP_HOTSPOT_SSID, AP_HOTSPOT_PASS);

  portalDns.setErrorReplyCode(DNSReplyCode::NoError);
  portalDns.start(53, "*", AP_LOCAL_IP);
  registerPortalRoutes();
  portalServer.begin();

  portalActive          = true;
  portalConnecting      = false;
  portalShutdownPending = false;
  portalStatusText      = "idle";
  portalStatusMsg       = "";
  wifiUiPhase           = WIFI_UI_PORTAL;
  wifiAnimStartMs       = millis();

  Serial.printf("[PORTAL] Hotspot aktif: SSID='%s' Pass='%s' IP=%s\n",
                AP_HOTSPOT_SSID, AP_HOTSPOT_PASS, WiFi.softAPIP().toString().c_str());
}

void stopWifiPortal() {
  if (!portalActive) return;

  portalDns.stop();
  portalServer.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);

  portalActive          = false;
  portalShutdownPending = false;
  Serial.println("[PORTAL] Hotspot setup dimatikan (mode WIFI_STA aktif).");
}

void handleWifiPortalAndState() {
  netBox.pauseRequested = (portalActive || portalConnecting);
  if (portalActive) {
    portalDns.processNextRequest();
    portalServer.handleClient();
  }

  if (portalConnecting) {
    if (WiFi.status() == WL_CONNECTED) {
      state.wifiEverConnected = true;
      state.wifiSsid          = pendingWifiSsid;
      state.wifiPass          = pendingWifiPass;
      if (!pendingBackendUrl.isEmpty() &&
          (pendingBackendUrl.startsWith("http://") || pendingBackendUrl.startsWith("https://"))) {
        state.backendUrl = pendingBackendUrl;
      }
      if (!pendingApiKey.isEmpty()) {
        state.deviceApiKey = pendingApiKey;
      }
      state.commAlertPending = false;
      state.commAlertMessage = "";
      saveSettingsToNVS();
      configTime(0, 0, NTP_SERVER_1, NTP_SERVER_2);

      connectedSsidDisplay    = state.wifiSsid;
      connectedIpDisplay      = WiFi.localIP().toString();
      portalConnecting        = false;
      portalStatusText        = "connected";
      portalStatusMsg         = "Berhasil terhubung ke '" + state.wifiSsid + "' (IP: " + connectedIpDisplay + ").";
      wifiUiPhase             = WIFI_UI_CONNECTED_ANIM;
      wifiAnimStartMs         = millis();
      wifiDisconnectedSinceMs = 0;
      portalShutdownPending   = true;
      portalShutdownAtMs      = millis() + PORTAL_AP_SHUTDOWN_MS;

      Serial.printf("[PORTAL] Terhubung ke Wi-Fi '%s' (IP: %s)\n",
                    connectedSsidDisplay.c_str(), connectedIpDisplay.c_str());
      beepWifiConnected();
    } else if (millis() - wifiConnectStartMs >= PORTAL_CONNECT_WAIT_MS) {
      WiFi.disconnect(false);
      portalConnecting = false;
      portalStatusText = "failed";
      portalStatusMsg  = "Gagal tersambung ke '" + pendingWifiSsid + "' dalam 20 detik. Cek kata sandi & pastikan Wi-Fi 2.4 GHz.";
      wifiUiPhase      = WIFI_UI_FAILED_ANIM;
      wifiAnimStartMs  = millis();
      Serial.printf("[PORTAL] Gagal menyambung ke '%s'\n", pendingWifiSsid.c_str());
    }
  }

  if (portalShutdownPending && (long)(millis() - portalShutdownAtMs) >= 0) {
    stopWifiPortal();
  }

  if (wifiUiPhase == WIFI_UI_CONNECTED_ANIM && (millis() - wifiAnimStartMs >= WIFI_ANIM_CONNECTED_MS)) {
    wifiUiPhase = WIFI_UI_NORMAL;
  } else if (wifiUiPhase == WIFI_UI_FAILED_ANIM && (millis() - wifiAnimStartMs >= WIFI_ANIM_FAILED_MS)) {
    wifiUiPhase = portalActive ? WIFI_UI_PORTAL : WIFI_UI_NORMAL;
  }

  // Fallback otomatis buka hotspot bila belum ada Wi-Fi atau putus > 30 detik
  if (!portalActive && !portalConnecting) {
    if (WiFi.status() == WL_CONNECTED) {
      state.wifiEverConnected = true;
      wifiDisconnectedSinceMs = 0;
    } else if (state.wifiSsid.isEmpty()) {
      startWifiPortal();
    } else {
      if (wifiDisconnectedSinceMs == 0) {
        wifiDisconnectedSinceMs = millis();
      } else if (millis() - wifiDisconnectedSinceMs >= WIFI_RECONNECT_FAIL_MS) {
        wifiDisconnectedSinceMs = 0;
        startWifiPortal();
      }
    }
  }
}

bool applyNewWifiWithRollback(const String& newSsid, const String& newPassword) {
  if (newSsid.length() < 1 || newSsid.length() > 32 ||
      newPassword.length() < 8 || newPassword.length() > 63) {
    return false;
  }

  netBox.pauseRequested = true;
  unsigned long waitNetStart = millis();
  while (netBox.inFlight && (millis() - waitNetStart < 4500UL)) {
    delay(25);
  }

  String oldSsid = state.wifiSsid;
  String oldPass = state.wifiPass;

  WiFi.disconnect(false);
  delay(200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(newSsid.c_str(), newPassword.c_str());

  unsigned long startAttempt = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - startAttempt < WIFI_CONNECT_TIMEOUT_MS)) {
    delay(250);
  }

  if (WiFi.status() == WL_CONNECTED) {
    state.wifiEverConnected = true;
    state.wifiSsid          = newSsid;
    state.wifiPass          = newPassword;
    state.commAlertPending = false;
    state.commAlertMessage = "";
    saveSettingsToNVS();

    connectedSsidDisplay = newSsid;
    connectedIpDisplay   = WiFi.localIP().toString();
    wifiUiPhase          = WIFI_UI_CONNECTED_ANIM;
    wifiAnimStartMs      = millis();
    beepWifiConnected();
    netBox.pauseRequested = false;
    return true;
  }

  // Rollback ke Wi-Fi lama di NVS
  WiFi.disconnect(false);
  delay(200);
  WiFi.mode(WIFI_STA);
  WiFi.begin(oldSsid.c_str(), oldPass.c_str());

  unsigned long rollbackStart = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - rollbackStart < WIFI_CONNECT_TIMEOUT_MS)) {
    delay(250);
  }

  state.wifiSsid         = oldSsid;
  state.wifiPass         = oldPass;
  state.commAlertPending = true;
  state.commAlertMessage = "Gagal menyambung ke Wi-Fi '" + newSsid + "' dalam 30 detik. Perangkat rollback ke '" + oldSsid + "'.";
  netBox.pauseRequested  = false;
  return false;
}


void recordCommandResult(long cmdId, const String& target, const String& action, bool success) {
  state.lastCmdId        = cmdId;
  state.lastCmdTarget    = target;
  state.lastCmdAction    = action;
  state.lastCmdStatus    = success ? "executed" : "failed";
  state.lastCmdUpdatedAt = getCurrentEpoch();
}

void processIncomingCommand(JsonVariantConst cmdObj) {
  if (cmdObj.isNull()) return;

  long   cmdId  = cmdObj["id"] | 0L;
  String target = cmdObj["target"] | "";
  if (target.isEmpty() || (cmdId > 0 && cmdId == state.lastCmdId)) return;

  if (target == "incubation") {
    String action = cmdObj["action"] | "";
    if (action == "start") {
      int startDay = 1;
      if (!cmdObj["start_day"].isNull()) {
        startDay = cmdObj["start_day"].is<int>() ? cmdObj["start_day"].as<int>() : -1;
      }
      if (state.incubationStatus == "running" || startDay < 1 || startDay > INCUBATION_TOTAL_DAYS) {
        recordCommandResult(cmdId, "incubation", "start", false);
      } else {
        startIncubationLocalOrRemote(startDay);
        recordCommandResult(cmdId, "incubation", "start", true);
      }
    } else if (action == "set_day") {
      int startDay = cmdObj["start_day"].is<int>() ? cmdObj["start_day"].as<int>() : -1;
      if (state.incubationStatus != "running" || startDay < 1 || startDay > INCUBATION_TOTAL_DAYS) {
        recordCommandResult(cmdId, "incubation", "set_day", false);
      } else {
        setIncubationDay(startDay);
        recordCommandResult(cmdId, "incubation", "set_day", true);
      }
    } else if (action == "stop") {
      stopIncubationLocalOrRemote();
      recordCommandResult(cmdId, "incubation", "stop", true);
    } else {
      recordCommandResult(cmdId, "incubation", action, false);
    }
  }
  else if (target == "lamp") {
    String mode = cmdObj["mode"] | "";
    if (mode == "auto") {
      state.lampMode        = "auto";
      state.lampFuzzyActive = true;
      state.lampFloatPct    = (float)state.lampIntensity;
      evaluateFuzzyControl();
      saveSettingsToNVS();
      recordCommandResult(cmdId, "lamp", "auto", true);
    } else if (mode == "manual") {
      int intensity = cmdObj["intensity"] | -1;
      if (intensity < 0 || intensity > LAMP_MANUAL_MAX_PCT) {
        recordCommandResult(cmdId, "lamp", "manual", false);
      } else {
        state.lampMode        = "manual";
        state.lampFuzzyActive = false;
        applyLampOutput(intensity);
        state.lampFloatPct    = (float)state.lampIntensity;
        saveSettingsToNVS();
        recordCommandResult(cmdId, "lamp", "manual", true);
      }
    } else {
      recordCommandResult(cmdId, "lamp", mode, false);
    }
  }
  else if (target == "ventilation") {
    String mode = cmdObj["mode"] | "";
    if (mode == "auto") {
      state.ventMode               = "auto";
      state.ventFuzzyActive        = false;
      state.ventForceEvalImmediate = true;
      evaluateFuzzyControl();
      saveSettingsToNVS();
      recordCommandResult(cmdId, "ventilation", "auto", true);
    } else if (mode == "manual") {
      int angle = cmdObj["angle"] | -1;
      if (angle < VENT_ANGLE_MIN || angle > VENT_ANGLE_MAX) {
        recordCommandResult(cmdId, "ventilation", "manual", false);
      } else {
        state.ventMode        = "manual";
        state.ventFuzzyActive = false;
        applyVentilationOutput(angle);
        saveSettingsToNVS();
        recordCommandResult(cmdId, "ventilation", "manual", true);
      }
    } else {
      recordCommandResult(cmdId, "ventilation", mode, false);
    }
  }
  else if (target == "turning") {
    String action = cmdObj["action"] | "";
    if (action == "turn_now") {
      bool canTurn = (state.incubationStatus == "running") &&
                     (state.stage == "turning") &&
                     state.encoderOk &&
                     !state.motorRunning;
      if (!canTurn) {
        recordCommandResult(cmdId, "turning", "turn_now", false);
      } else {
        startTurningCycle();
        recordCommandResult(cmdId, "turning", "turn_now", true);
      }
    } else {
      recordCommandResult(cmdId, "turning", action, false);
    }
  }
  else if (target == "buzzer") {
    String action = cmdObj["action"] | "";
    if (action == "mute") {
      setBuzzerMuted(true);
      showOledToast("BUZZER: MUTE", "Dibisukan via Web");
      recordCommandResult(cmdId, "buzzer", "mute", true);
    } else if (action == "unmute") {
      setBuzzerMuted(false);
      triggerBuzzerCue(BZ_CUE_CLICK);
      showOledToast("BUZZER: AKTIF", "Lagu Rock Siap!");
      recordCommandResult(cmdId, "buzzer", "unmute", true);
    } else if (action == "test_rock") {
      triggerBuzzerCue(BZ_CUE_PREVIEW_ROCK);
      showOledToast("TES LAGU ROCK", "Dipicu dari Web");
      recordCommandResult(cmdId, "buzzer", "test_rock", true);
    } else if (action == "style_beat") {
      state.buzzerStyle = 0;
      setBuzzerMuted(false);
      triggerBuzzerCue(BZ_CUE_PREVIEW_ROCK);
      recordCommandResult(cmdId, "buzzer", "style_beat", true);
    } else if (action == "style_tone") {
      state.buzzerStyle = 1;
      setBuzzerMuted(false);
      triggerBuzzerCue(BZ_CUE_PREVIEW_ROCK);
      recordCommandResult(cmdId, "buzzer", "style_tone", true);
    } else if (action == "style_numb") {
      state.buzzerStyle = 2;
      setBuzzerMuted(false);
      triggerBuzzerCue(BZ_CUE_PREVIEW_ROCK);
      showOledToast("LINKIN PARK!", "Numb Dipilih");
      recordCommandResult(cmdId, "buzzer", "style_numb", true);
    } else {
      recordCommandResult(cmdId, "buzzer", action, false);
    }
  }
  else {
    String fallbackAction = cmdObj["action"] | (cmdObj["mode"] | "unknown");
    recordCommandResult(cmdId, target, fallbackAction, false);
  }
}

void processIncomingSettings(JsonVariantConst settingsObj) {
  if (settingsObj.isNull()) return;
  bool changed = false;

  if (!settingsObj["target_temperature"].isNull()) {
    float newTarget = settingsObj["target_temperature"].as<float>();
    if (newTarget >= TEMP_SAFE_MIN && newTarget <= TEMP_SAFE_MAX &&
        fabs(newTarget - state.targetTemperature) > 0.01f) {
      state.targetTemperature = newTarget;
      changed = true;
    }
  }

  JsonVariantConst motorObj = settingsObj["motor"];
  if (!motorObj.isNull()) {
    int interval = motorObj["interval_minutes"] | state.motorIntervalMinutes;
    int duration = motorObj["duration_seconds"] | state.motorDurationSeconds;
    int speed    = motorObj["speed_percent"]    | state.motorSpeedPercent;

    if (interval >= MOTOR_INTERVAL_MIN && interval <= MOTOR_INTERVAL_MAX &&
        duration >= MOTOR_DURATION_MIN && duration <= MOTOR_DURATION_MAX &&
        speed    >= MOTOR_SPEED_MIN    && speed    <= MOTOR_SPEED_MAX) {
      if (interval != state.motorIntervalMinutes ||
          duration != state.motorDurationSeconds ||
          speed    != state.motorSpeedPercent) {
        state.motorIntervalMinutes = interval;
        state.motorDurationSeconds = duration;
        state.motorSpeedPercent    = speed;
        if (state.incubationStatus == "running" && state.stage == "turning" && !state.motorRunning) {
          time_t baseTime = (state.lastTurnedEpoch > 0) ? state.lastTurnedEpoch : getCurrentEpoch();
          state.nextTurningEpoch = baseTime + (state.motorIntervalMinutes * 60L);
        }
        changed = true;
      }
    }
  }

  if (changed) {
    state.ventForceEvalImmediate = true;
    saveSettingsToNVS();
    evaluateFuzzyControl();
  }

  JsonVariantConst wifiObj = settingsObj["wifi"];
  if (!wifiObj.isNull()) {
    String newSsid = wifiObj["ssid"]     | "";
    String newPass = wifiObj["password"] | "";
    if (!newSsid.isEmpty() && !newPass.isEmpty() &&
        (newSsid != state.wifiSsid || newPass != state.wifiPass)) {
      applyNewWifiWithRollback(newSsid, newPass);
    }
  }
}

// ============================================================================
// 17. PENGIRIMAN TELEMETRI MQTT TIAP 5 DETIK
// ============================================================================
void sendTelemetryAndPollBackend() {
  if (portalActive || portalConnecting || state.wifiSsid.isEmpty()) {
    state.backendConnected = false;
    return;
  }

  if (WiFi.status() != WL_CONNECTED) {
    state.backendConnected = false;
    WiFi.reconnect();
    return;
  }

  time_t nowEpoch = getCurrentEpoch();
  String nowIso   = formatIso8601Utc(nowEpoch);

  JsonDocument doc;
  doc["device_id"]          = DEVICE_ID;
  doc["connection"]         = "online";
  doc["updated_at"]         = nowIso;
  doc["temperature"]        = state.temperature;
  doc["target_temperature"] = state.targetTemperature;
  doc["humidity"]           = (int)round(state.humidity);

  JsonObject inc = doc["incubation"].to<JsonObject>();
  inc["status"]     = state.incubationStatus;
  inc["total_days"] = INCUBATION_TOTAL_DAYS;
  if (state.incubationStatus == "idle") {
    inc["current_day"] = nullptr;
    inc["started_at"]  = nullptr;
    inc["finish_at"]   = nullptr;
    inc["stage"]       = nullptr;
  } else {
    inc["current_day"] = state.currentDay;
    inc["started_at"]  = formatIso8601Utc(state.startedAtEpoch);
    inc["finish_at"]   = formatIso8601Utc(state.finishAtEpoch);
    inc["stage"]       = state.stage;
  }

  // Perbarui status komponen hardware (RTC 0x68, OLED-1 Wire 0x3C, OLED-2 I2C_Dua 0x3C, & Servo SG90)
  // terlebih dahulu agar ringkasan buildDeviceCondition() dan active_alerts konsisten pada siklus ini.
  refreshHardwareStatus();

  String sysHealth, sysSummary;
  buildDeviceCondition(sysHealth, sysSummary);
  JsonObject cond = doc["device_condition"].to<JsonObject>();
  cond["system_health"]  = sysHealth;
  cond["uptime_seconds"] = (unsigned long)(millis() / 1000UL);
  cond["summary"]        = sysSummary;

  JsonObject lamp = doc["lamp"].to<JsonObject>();
  lamp["mode"]         = state.lampMode;
  lamp["intensity"]    = state.lampIntensity;
  lamp["fuzzy_active"] = state.lampFuzzyActive;

  JsonObject vent = doc["ventilation"].to<JsonObject>();
  vent["mode"]         = state.ventMode;
  vent["angle"]        = state.ventAngle;
  vent["fuzzy_active"] = state.ventFuzzyActive;

  JsonObject motor = doc["motor"].to<JsonObject>();
  motor["running"]    = state.motorRunning;
  motor["encoder_ok"] = state.encoderOk;

  JsonObject turning = doc["turning"].to<JsonObject>();
  turning["status"] = state.turningStatus;
  if (state.lastTurnedEpoch > 0) {
    turning["last_turned_at"] = formatIso8601Utc(state.lastTurnedEpoch);
  } else {
    turning["last_turned_at"] = nullptr;
  }
  if (state.incubationStatus == "running" && state.stage == "turning" && state.nextTurningEpoch > 0) {
    turning["next_turning_at"] = formatIso8601Utc(state.nextTurningEpoch);
  } else {
    turning["next_turning_at"] = nullptr;
  }

  JsonObject wifi = doc["wifi"].to<JsonObject>();
  wifi["connected"] = true;
  wifi["ssid"]      = WiFi.SSID();
  wifi["rssi"]      = WiFi.RSSI();

  JsonObject bz = doc["buzzer"].to<JsonObject>();
  bz["muted"] = state.buzzerMuted;
  bz["style"] = (state.buzzerStyle == 2) ? "numb" : ((state.buzzerStyle == 1) ? "rock_tone" : "rock_beat");

  if (state.lastCmdId > 0) {
    JsonObject lastCmd = doc["last_command"].to<JsonObject>();
    lastCmd["id"]         = state.lastCmdId;
    lastCmd["target"]     = state.lastCmdTarget;
    lastCmd["action"]     = state.lastCmdAction;
    lastCmd["status"]     = state.lastCmdStatus;
    lastCmd["updated_at"] = formatIso8601Utc(state.lastCmdUpdatedAt);
  } else {
    doc["last_command"] = nullptr;
  }

  JsonArray alertsArr = doc["active_alerts"].to<JsonArray>();
  if (state.temperature > TEMP_SAFE_MAX) {
    JsonObject a = alertsArr.add<JsonObject>();
    a["type"]      = "over_temperature";
    a["severity"]  = "high";
    a["message"]   = "Suhu " + String(state.temperature, 1) + "°C melewati batas atas (" + String(TEMP_SAFE_MAX, 1) + "°C)";
    a["timestamp"] = nowIso;
    a["status"]    = "active";
  }
  if (state.temperature < TEMP_SAFE_MIN) {
    JsonObject a = alertsArr.add<JsonObject>();
    a["type"]      = "low_temperature";
    a["severity"]  = "low";
    a["message"]   = "Suhu " + String(state.temperature, 1) + "°C di bawah batas bawah (" + String(TEMP_SAFE_MIN, 1) + "°C)";
    a["timestamp"] = nowIso;
    a["status"]    = "active";
  }
  if (state.sensorError) {
    JsonObject a = alertsArr.add<JsonObject>();
    a["type"]      = "sensor_error";
    a["severity"]  = "medium";
    a["message"]   = "Pembacaan sensor SHT30/SHT31 gagal 3 kali berturut-turut";
    a["timestamp"] = nowIso;
    a["status"]    = "active";
  }
  float humMinBound, humMaxBound;
  getActiveHumidityBounds(humMinBound, humMaxBound);
  String phaseLabel = isIncubationLockdownPhase() ? "Fase Lockdown" : "Fase Setter";
  if (!state.sensorError && (state.humidity < humMinBound || state.humidity > humMaxBound)) {
    JsonObject a = alertsArr.add<JsonObject>();
    a["type"]     = "humidity_warning";
    a["severity"] = "medium";
    a["message"]  = (state.humidity < humMinBound)
      ? ("Kelembapan " + String((int)round(state.humidity)) + "% di bawah batas minimal " + phaseLabel + " (" + String((int)humMinBound) + "%)")
      : ("Kelembapan " + String((int)round(state.humidity)) + "% melewati batas maksimal " + phaseLabel + " (" + String((int)humMaxBound) + "%)");
    a["timestamp"] = nowIso;
    a["status"]    = "active";
  }
  if (state.commAlertPending) {
    JsonObject a = alertsArr.add<JsonObject>();
    a["type"]      = "communication";
    a["severity"]  = "medium";
    a["message"]   = state.commAlertMessage;
    a["timestamp"] = nowIso;
    a["status"]    = "active";
  }

  if (!state.encoderOk || state.turningStatus == "fault") {
    JsonObject a = alertsArr.add<JsonObject>();
    a["type"]      = "motor_fault";
    a["severity"]  = "high";
    a["message"]   = "Motor pembalik telur mengalami gangguan (Stepper 28BYJ-48 / ULN2003)";
    a["timestamp"] = nowIso;
    a["status"]    = "active";
  }

  // Deteksi komponen hardware penting (RTC 0x68 di Wire, OLED-1 di Wire, OLED-2 di I2C_Dua, & Servo SG90)
  // Catatan: refreshHardwareStatus() memanggil I2C_Dua.endTransmission() khusus untuk OLED-2.
  String hwFaults = getHardwareFaultComponents();
  if (!hwFaults.isEmpty()) {
    JsonObject a = alertsArr.add<JsonObject>();
    a["type"]      = "hardware_fault";
    a["severity"]  = "high";
    a["message"]   = "Komponen hardware tidak terhubung / gagal respons: " + hwFaults + ". Periksa sambungan kabel dan catu daya modul terkait.";
    a["timestamp"] = nowIso;
    a["status"]    = "active";
  }

  String payload;
  serializeJson(doc, payload);

  if (netBox.mutex != NULL) {
    if (xSemaphoreTake(netBox.mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
      if (!netBox.inFlight && !netBox.jobPending) {
        netBox.payload  = payload;
        netBox.jobPending = true;
      }
      xSemaphoreGive(netBox.mutex);
    }
  }
}

void telemetryNetworkTask(void* pvParameters) {
  (void)pvParameters;
  mqttClient.setServer(MQTT_BROKER_HOST, MQTT_BROKER_PORT);
  if (!mqttClient.setBufferSize(2048)) {
    Serial.println("[MQTT] Gagal mengalokasikan buffer paket 2048 byte.");
  }
  mqttClient.setKeepAlive(30);
  mqttClient.setSocketTimeout(3);
  mqttClient.setCallback(handleMQTTMessage);
  snprintf(mqttTelemetryTopic, sizeof(mqttTelemetryTopic), "hatchery/%s/telemetry", DEVICE_ID);
  snprintf(mqttResponseTopic, sizeof(mqttResponseTopic), "hatchery/%s/response", DEVICE_ID);
  unsigned long lastConnectAttemptMs = 0;
  unsigned long responseWaitStartedMs = 0;
  bool waitingForResponse = false;
  bool responseTimeoutReported = false;

  for (;;) {
    if (netBox.mutex == NULL) {
      vTaskDelay(pdMS_TO_TICKS(80));
      continue;
    }

    if (netBox.pauseRequested || WiFi.status() != WL_CONNECTED) {
      if (mqttClient.connected()) mqttClient.disconnect();
      if (waitingForResponse) {
        waitingForResponse = false;
        setMQTTResult(false, "", -1);
      }
      vTaskDelay(pdMS_TO_TICKS(80));
      continue;
    }

    if (!mqttClient.connected()) {
      if (millis() - lastConnectAttemptMs >= 5000UL) {
        lastConnectAttemptMs = millis();
        if (mqttClient.connect(DEVICE_ID, DEVICE_ID, state.deviceApiKey.c_str())) {
          Serial.printf("[MQTT] Terhubung ke %s:%u\n", MQTT_BROKER_HOST, MQTT_BROKER_PORT);
          if (!mqttClient.subscribe(mqttResponseTopic)) {
            Serial.println("[MQTT] Subscribe topik balasan gagal.");
            mqttClient.disconnect();
            setMQTTResult(false, "", -1);
          }
        } else {
          Serial.printf("[MQTT] Koneksi gagal (state %d), mencoba ulang.\n", mqttClient.state());
          setMQTTResult(false, "", -1);
        }
      }
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }

    mqttClient.loop();
    if (mqttResponseReceived) {
      mqttResponseReceived = false;
      waitingForResponse = false;
      responseTimeoutReported = false;
    }

    String localPayload;
    bool   hasJob = false;

    if (xSemaphoreTake(netBox.mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
      if (netBox.jobPending) {
        localPayload = netBox.payload;
        netBox.jobPending = false;
        netBox.inFlight   = true;
        hasJob            = true;
      }
      xSemaphoreGive(netBox.mutex);
    }

    if (hasJob) {
      if (mqttClient.publish(mqttTelemetryTopic, localPayload.c_str())) {
        waitingForResponse = true;
        responseWaitStartedMs = millis();
        responseTimeoutReported = false;
      } else {
        Serial.println("[MQTT] Gagal mengirim telemetri (ukuran paket atau koneksi).");
        setMQTTResult(false, "", -1);
      }
    }

    if (waitingForResponse && !responseTimeoutReported &&
        millis() - responseWaitStartedMs >= 15000UL) {
      responseTimeoutReported = true;
      Serial.println("[MQTT] Timeout menunggu balasan backend.");
      setMQTTResult(false, "", -1);
    }

    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

void applyPendingNetworkResult() {
  if (netBox.mutex == NULL) return;
  bool hasResult = false;
  bool ok = false;
  String body;
  int resultCode = -1;

  if (xSemaphoreTake(netBox.mutex, pdMS_TO_TICKS(5)) == pdTRUE) {
    if (netBox.resultReady) {
      hasResult          = true;
      ok                 = netBox.resultConnected;
      body               = netBox.resultBody;
      resultCode         = netBox.resultCode;
      netBox.resultReady = false;
      netBox.resultBody  = "";
    }
    xSemaphoreGive(netBox.mutex);
  }
  if (!hasResult) return;

  state.backendChecked = true;
  if (ok) {
    state.backendConnected = true;
    if (state.commAlertPending) state.commAlertPending = false;

    if (body.length() > 2) {
      JsonDocument respDoc;
      if (!deserializeJson(respDoc, body)) {
        if (!respDoc["pending_command"].isNull()) {
          processIncomingCommand(respDoc["pending_command"]);
        } else if (!respDoc["command"].isNull()) {
          processIncomingCommand(respDoc["command"]);
        }
        if (!respDoc["settings"].isNull()) {
          processIncomingSettings(respDoc["settings"]);
        }
      }
    }
  } else {
    state.backendConnected = false;
    Serial.printf("[MQTT] Gagal kirim telemetri (kode %d)\n", resultCode);
  }
}

